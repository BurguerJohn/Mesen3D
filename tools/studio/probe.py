"""Find candidate SNES memory fields using only inputs, OAM, PPU scroll and WRAM.

No pack-specific addresses, schemas, renderer snapshots or ROM contents are read.
"""
from collections import defaultdict
from dataclasses import dataclass
from itertools import groupby
import math

import numpy as np

from .emulator import controls
from .sprites import WIDTH, HEIGHT
from .wram import read_trace


@dataclass
class Cluster:
    x: float
    y: float
    pieces: int
    pose: tuple


def clusters(frame):
    """Cluster nearby OAM rectangles in each palette and OBJ character bank."""
    entries = defaultdict(list)
    oam = frame.oam
    for slot in range(128):
        x, y, tile, flags = oam[4*slot:4*slot+4]
        extra = oam[512+slot//4] >> (2*(slot % 4)) & 3
        mode = frame.mode | (extra & 2) << 2
        x -= (extra & 1)*256
        y = y if y < 224 else y-256
        w, h = WIDTH[mode], HEIGHT[mode]
        if 0 < x+w and x < 256 and y+h > 0:
            entries[flags & 15].append((x, y, w, h, tile, flags >> 6))
    for palette, sprites in entries.items():
        remaining = list(dict.fromkeys(sprites))
        groups = []
        while remaining:
            queue = [remaining.pop()]
            component = []
            while queue:
                item = queue.pop()
                component.append(item)
                x, y, w, h = item[:4]
                for other in remaining[:]:
                    left, top, width, height = other[:4]
                    if left <= x+w+3 and left+width+3 >= x and top <= y+h+3 and top+height+3 >= y:
                        remaining.remove(other)
                        queue.append(other)
            x0 = min(s[0] for s in component)
            x1 = max(s[0]+s[2] for s in component)
            y0 = min(s[1] for s in component)
            y1 = max(s[1]+s[3] for s in component)
            if x1-x0 > 112 or y1-y0 > 112:
                continue
            pose = tuple(sorted((s[4], s[5], s[2]) for s in component))
            groups.append(Cluster((x0+x1)/2, (y0+y1)/2, len(component), pose))
        if groups:
            yield palette, groups


def tracking(frames, inputs):
    """Prefer groups that persist, animate and respond to the D-pad in world space."""
    routes = defaultdict(list)
    scroll = np.array([(s.scroll_x, s.scroll_y) for s in frames], dtype=np.float64)
    scroll = np.unwrap((scroll % 1024)*math.tau/1024, axis=0)*1024/math.tau
    previous = {}
    for index, frame in enumerate(frames):
        for key, components in clusters(frame):
            last = previous.get(key)
            def affinity(group):
                dx, dy = (group.x-last.x, group.y-last.y) if last else (group.x-128, group.y-112)
                return min(group.pieces, 12) - math.hypot(dx, dy)/(8 if last else 80)
            chosen = max(components, key=affinity)
            previous[key] = chosen
            routes[key].append((index, chosen))
    commands = np.zeros((len(frames), 2))
    start = 0
    for end, pressed in controls(inputs, len(frames)):
        commands[start:end] = (int("right" in pressed)-int("left" in pressed),
                               int("down" in pressed)-int("up" in pressed))
        start = end
    best, rank = None, -1
    for key, route in routes.items():
        if len(route) < 4:
            continue
        indices = np.array([n for n, _ in route])
        xy = np.array([(s.x, s.y) for _, s in route])
        world = xy + scroll[indices]
        step = np.diff(world, axis=0)
        follow = (np.clip(step, -3, 3)*commands[indices[:-1]]).sum(axis=1)
        valid = np.diff(indices) == 1
        alignment = np.clip(follow[valid].mean(), -1, 1) if valid.any() else 0
        motion = np.clip(np.ptp(world, axis=0).sum()/75, 0, 1)
        variety = min(len({s.pose for _, s in route})/6, 1)
        size = min(float(np.median([s.pieces for _, s in route]))/5, 1)
        score = len(route)/len(frames)*(2+size+variety+alignment*2+motion)
        if score > rank:
            rank, best = score, (key, route)
    if best is None:
        raise ValueError("Sem sprites rastreáveis. Capture mais quadros durante o movimento.")
    selected, route = best
    xy = np.full_like(scroll, np.nan)
    events = np.zeros(len(frames), bool)
    for i, (n, group) in enumerate(route):
        xy[n] = group.x, group.y
        if i and n == route[i-1][0]+1:
            events[n] = group.pose != route[i-1][1].pose
    return scroll, xy, events, selected


def rank(values, limit=12, *, word=False):
    addresses = np.flatnonzero(np.isfinite(values) & (values > 0))
    ordered = addresses[np.argsort(-values[addresses], kind="stable")[:limit]]
    return [entry(addr, values[addr], word) for addr in ordered]


def entry(addr, score, word=False):
    return {"offset": int(addr), "hex": f"0x{addr:04x}", "type": "H" if word else "B",
            "score": round(float(score), 6)}


def words(ram, ids):
    return ram[:, ids].astype(np.float32) + 256*ram[:, ids+1].astype(np.float32)


def chunks(array, size=1024):
    for lower in range(0, len(array), size):
        yield array[lower:lower+size]


def map_signatures(dimensions, tables):
    """Group matching page grids even when no scalar field identifies the room."""
    if not tables or not dimensions or dimensions[0].get("directory") != tables[0]["hex"]:
        return []
    grid, table = dimensions[0], tables[0]
    steps = [value for row in table["initial"] for value in row if value]
    if not steps:
        return []
    # This is the observed alignment. More traces can reduce the common divisor.
    alignment = math.gcd(*steps)
    groups, result = {}, []
    for (x, y), offsets in zip(grid["values"], table["initial"]):
        width, height = x + grid["origin"], y + grid["origin"]
        pages = [value // alignment for value in offsets]
        signature = width, height, *pages
        group = groups.setdefault(signature, len(groups)+1)
        result.append({"group": group, "width": width, "height": height, "pages": pages,
                       "alignment": alignment, "directory": table["hex"],
                       "limits": [grid["hex"], f'0x{grid["y"]:04x}']})
    return result


class Probe:
    """Scores both odd and even 16-bit addresses, retaining ambiguous candidates."""
    def __init__(self, recordings):
        if not recordings:
            raise ValueError("Selecione pelo menos uma captura.")
        data, signals, self.sessions = [], [], []
        self.ranges = []
        start = 0
        for rec in recordings:
            frames = list(read_trace(rec))
            if len(frames) < 8:
                raise ValueError("Use pelo menos oito quadros por captura.")
            scroll, hero, changed, selected = tracking(frames, rec.data["inputs"])
            # Limit memory use while keeping consecutive frames for timers.
            count = min(len(frames), max(60, 1200//len(recordings)))
            data.append(np.frombuffer(b"".join(f.ram for f in frames[:count]), np.uint8).reshape(count, -1))
            signals.append(np.column_stack([scroll, hero, changed])[:count])
            self.sessions.append({"scene": rec.data.get("state_name") or rec.data["scene"],
                                  "capture": rec.folder.name,
                                  "frames": count, "palette": selected >> 1, "bank": selected & 1,
                                  "tracked": int(np.isfinite(hero[:count, 0]).sum())})
            self.ranges.append(slice(start, start+count))
            start += count
        self.ram = np.concatenate(data)
        signals = np.vstack(signals)
        self.scroll = np.rint(signals[:, :2])
        self.visible = np.isfinite(signals[:, 2])
        self.world = signals[:, 2:4] + self.scroll
        self.pose_changes = signals[:, 4].astype(bool)
        self.continuous = np.ones(len(self.ram), bool)
        for section in self.ranges:
            self.continuous[section.start] = False
        self.size = self.ram.shape[1]

    def shifted(self, signal, lag):
        result = signal.copy()
        for section in self.ranges:
            part = signal[section]
            result[section] = part[np.clip(np.arange(len(part))+lag, 0, len(part)-1)]
        return result

    def cameras(self):
        scores = np.zeros((2, self.size))
        for axis in range(2):
            reference = self.scroll[:, axis] % 1024
            if np.ptp(reference) == 0:
                continue
            # Prefilter using an absolute match on a small sample. Allow for
            # a frame of lag between game state and the PPU scroll latch.
            ids = np.arange(self.size-1)
            sample = np.arange(0, len(reference), max(1, len(reference)//50))
            probe = words(self.ram[sample], ids)
            distance = np.abs(probe % 1024 - reference[sample, None])
            matches = np.minimum(distance, 1024-distance) <= 12
            ids = ids[matches.mean(axis=0) >= .6]
            for block in chunks(ids):
                values = words(self.ram, block)
                for lag in (-1, 0, 1, 2):
                    target = self.shifted(reference, lag)[:, None]
                    delta = np.abs(values % 1024-target)
                    close = np.minimum(delta, 1024-delta)
                    score = .73*(close == 0).mean(axis=0)+.22*(close < 3).mean(axis=0)
                    score += .05*(values == target).mean(axis=0)
                    scores[axis, block] = np.maximum(scores[axis, block], score)
        # X and Y often occur together, sometimes separated by fractional bytes.
        paired = np.zeros_like(scores)
        for distance in range(2, 9):
            pair = scores[0, :-distance] * scores[1, distance:]
            paired[0, :-distance] = np.maximum(paired[0, :-distance], pair)
            paired[1, distance:] = np.maximum(paired[1, distance:], pair)
        return scores + .08*paired

    def positions(self):
        scores = np.zeros((2, self.size))
        varied = np.ptp(self.ram, axis=0) != 0
        candidate = np.flatnonzero(varied[:-1] | varied[1:])
        for axis in range(2):
            target = self.world[:, axis]
            if not self.visible.any() or np.ptp(target[self.visible]) < 5:
                continue
            for block in chunks(candidate):
                values = words(self.ram, block)
                delta = np.abs(values[self.visible]-target[self.visible, None])
                possible = (delta < 72).mean(axis=0) > .6
                if not possible.any():
                    continue
                ids = block[possible]
                source = values[:, possible]
                for lag in (-1, 0, 1, 2):
                    signal = self.shifted(target, lag)
                    visible = np.isfinite(signal)
                    error = source[visible]-signal[visible, None]
                    gap = np.abs(error-np.median(error, axis=0))
                    # A consistent centre/feet offset is normal for an OBJ.
                    track = 1/(1+(gap/4)**2)
                    score = .92*track.mean(axis=0)+.08*(np.abs(error) <= 20).mean(axis=0)
                    scores[axis, ids] = np.maximum(scores[axis, ids], score)
        return scores

    def animation(self, center):
        pose = np.zeros(self.size)
        timer = np.zeros(self.size)
        continuous = self.continuous & self.visible & np.roll(self.visible, 1)
        for ids in chunks(np.flatnonzero(np.ptp(self.ram, axis=0) > 0)):
            value = self.ram[:, ids].astype(np.int16)
            diff = np.diff(value, axis=0, prepend=value[0:1])
            adjacent = np.exp(-np.abs(ids-center)/64) if center else 0.
            steps = diff[self.continuous]
            up = (steps == 1).mean(axis=0)
            down = (steps == -1).mean(axis=0)
            ticks = np.maximum(up, down)
            # A reset moves against a counter's normal direction. An extra
            # pixel of movement on a scrolling axis is not a timer reset.
            resets = np.where(up > down, steps < -1, steps > 1)
            reset_count = resets.sum(axis=0)
            animation = self.pose_changes[self.continuous, None]
            coincidence = (resets & animation).sum(axis=0)/np.maximum(1, reset_count)
            timer[ids] = ticks*(.45+.55*np.minimum(reset_count/6, 1))*(1+adjacent)*(1+.4*coincidence)
            transition = (diff != 0) & continuous[:, None]
            for lag in (-2, -1, 0, 1, 2):
                event = self.shifted(self.pose_changes, lag) & continuous
                overlap = (transition & event[:, None]).sum(axis=0)
                f1 = 2*overlap/np.maximum(1, transition.sum(axis=0)+event.sum())
                pose[ids] = np.maximum(pose[ids], f1*(1+.6*adjacent))
        return pose, timer

    def transitions(self):
        """Group simultaneous changes across many pages into probable transitions."""
        activity = np.zeros(len(self.ram), np.int32)
        activity[1:] = (self.ram[1:] != self.ram[:-1]).sum(axis=1)
        activity[~self.continuous] = 0
        boundaries = np.zeros(len(self.ram), bool)
        segments = []
        for section in self.ranges:
            changes = activity[section]
            threshold = max(30, 3*np.median(changes), np.percentile(changes, 90)*1.9)
            peaks = np.flatnonzero(changes >= threshold) + section.start
            start = section.start
            for _, run in groupby(enumerate(peaks), lambda item: item[1]-item[0]):
                positions = [item[1] for item in run]
                first, last = positions[0], positions[-1]
                if first-start > 5:
                    segments.append(slice(start, first))
                boundaries[max(section.start, first-2):min(section.stop, last+3)] = True
                start = last+1
            if section.stop-start >= 4:
                segments.append(slice(start, section.stop))
        return boundaries, segments or self.ranges

    def maps(self, camera):
        boundaries, groups = self.transitions()
        stable = np.ones(self.size, bool)
        # Compare interior frames separately. Large bulk updates are evidence
        # of loading a map, not hundreds of independent room changes.
        for region in groups:
            values = self.ram[region]
            stable &= np.ptp(values, axis=0) == 0
        representative = self.ram[[(s.start+s.stop)//2 for s in groups]]
        varies = np.ptp(representative, axis=0) != 0
        changed_at_load = np.zeros(self.size, bool)
        for index in np.flatnonzero(boundaries):
            if index > 0:
                changed_at_load |= self.ram[index] != self.ram[index-1]
        # Short, constant fields near the camera are preferable to huge
        # stretches of lookup tables that also survive a room change.
        distance = np.arange(self.size)
        proximity = np.exp(-np.abs(distance-camera)/96) if camera else np.zeros(self.size)
        ids = stable & (varies | changed_at_load)
        isolated = np.convolve(ids.astype(float), np.ones(17), mode="same")
        score = ids*(.3+.2*changed_at_load+.15/(1+isolated)+.25*proximity+
                     .15*(np.max(representative, axis=0) < 128))
        scenes = np.stack([self.ram[s.start+(s.stop-s.start)//2] for s in self.ranges])
        varies_in_play = np.ptp(scenes, axis=0) > 0
        # Include fields which identify a chapter but stay constant across
        # separate areas. They cannot by themselves distinguish those maps.
        chapter = rank(score*(~varies_in_play)*(scenes[0] > 0))
        rooms = rank(score*varies_in_play)

        # A page grid is often stored as two short dimensions in the same
        # neighbourhood as a scroll mirror. See whether observed offsets fit.
        maximum = np.array([self.scroll[s].max(axis=0) for s in self.ranges])
        pages = np.floor(np.maximum(maximum, 0)/256)
        dimensions = []
        for step in (1, 2):
            offsets = np.flatnonzero(stable[:-step] & stable[step:] &
                                     (varies_in_play[:-step] | varies_in_play[step:]))
            x, y = scenes[:, offsets], scenes[:, offsets+step]
            valid = ((x >= pages[:, :1]) & (y >= pages[:, 1:]) &
                     (x < 64) & (y < 64) & (x+y > 0)).all(axis=0)
            fits = (x == pages[:, :1]).mean(axis=0)+(y == pages[:, 1:]).mean(axis=0)
            paired = stable[(offsets+step*2) % self.size]
            for idx in np.flatnonzero(valid):
                address = int(offsets[idx])
                weight = float(fits[idx]+.5*proximity[address]+.1*paired[idx])
                dimensions.append(dict(entry(address, weight), y=address+step,
                                       values=np.stack([x[:, idx], y[:, idx]], axis=1).tolist()))
        # Page-offset tables: a run of aligned little-endian offsets with
        # successive nonzero entries separated by a repeated byte distance.
        tables = []
        offsets = np.flatnonzero(stable[:-18] & varies_in_play[1:-17] & (scenes[:, :-18] == 0).all(axis=0))
        if len(offsets):
            offsets = offsets[(scenes[:, offsets[:, None]+np.arange(0, 18, 2)] == 0).all(axis=(0, 2))]
        if len(offsets):
            data = scenes[:, offsets[:, None]+np.arange(1, 19, 2)].astype(int)
            deltas = np.diff(data, axis=2)
            repeat = ((deltas[:, :, 1:] == deltas[:, :, :-1]) & (deltas[:, :, 1:] > 0)).mean(axis=(0, 2))
            for index in np.flatnonzero(repeat > .5):
                address = offsets[index]
                previous = scenes[:, max(0, address-2):address+1]
                start = float((previous == 0).all())
                tables.append(dict(entry(address, repeat[index]+start, True),
                                   initial=(data[:, index, :3]*256).tolist()))
            tables.sort(key=lambda row: -row["score"])
        # A directory of pages often uses padded rows. The first column
        # may contain offset zero, so start looking for padding at column 1.
        # Verify a shared row boundary and estimate the number of used rows
        # separately in every scene before rewarding a pair of dimensions.
        if tables:
            start = tables[0]["offset"]
            data = scenes[:, start+1:start+1+2*64*64:2]
            padding = np.flatnonzero((data[:, 1:64] == 0).all(axis=0))
            if len(padding):
                width = int(padding[0])+1
                pitch = 1 << width.bit_length()
                rows = data.shape[1]//pitch
                if rows and width >= 4:
                    grid = data[:, :rows*pitch].reshape(len(scenes), rows, pitch)
                    used = (grid[:, :, :width] != 0).any(axis=2)
                    heights = np.cumprod(used, axis=1).sum(axis=1)
                    tables[0].update(columns=width, rows=heights.tolist(), pitch=pitch)
                    for candidate in dimensions:
                        x, y = np.asarray(candidate["values"]).T
                        for origin in (0, 1):
                            if np.all(x + origin == width) and np.all(y + origin == heights):
                                candidate["score"] += 2.
                                candidate["origin"] = origin
                                candidate["directory"] = tables[0]["hex"]
        dimensions.sort(key=lambda row: -row["score"])
        return rooms, chapter, dimensions[:12], tables[:12]

    def actor_table(self, x_location, y_location):
        """Infer row starts from active/inactive runs around the position pair.
        Look for other records with the same coordinate layout. Empty slots
        between two active actors still constrain their common stride.
        """
        if not x_location or not y_location or abs(x_location-y_location) > 32:
            return []
        first = min(x_location, y_location)
        start = max(0, first-64)
        stop = min(self.size-4, first+8192)
        region = self.ram[:, start:stop]
        present = (region != 0).mean(axis=0)
        possible = np.flatnonzero((present > .08) & (np.roll(present, 1) < .025))
        bases = [start+int(k) for k in possible if start+k <= first]
        results = []
        for base in bases:
            dx, dy = x_location-base, y_location-base
            if max(dx, dy) > 48:
                continue
            peers = []
            # Actor records tend to use the same flags for "active" even
            # across different types. Exclude transient state changes.
            common = np.flatnonzero(np.bincount(self.ram[:, base]) >= .08*len(self.ram))
            common = common[common != 0]
            for offset in possible:
                address = start+int(offset)
                if address <= max(x_location, y_location)+2 or address+max(dx, dy)+2 >= self.size:
                    continue
                data = self.ram[:, address:address+max(dx, dy)+2]
                x, y = words(data, np.array([dx, dy])).T
                moving = (data[:, 0] != 0) & (x > 0) & (x < 8192) & (y > 0) & (y < 8192)
                if moving.sum() < 8 or np.ptp(x[moving])+np.ptp(y[moving]) < 4:
                    continue
                # Compare occupancy and flag patterns, including fields after
                # the position. This penalizes unrelated scrolling buffers.
                length = min(48, self.size-address)
                a = self.ram[:, base:base+length] != 0
                b = self.ram[moving, address:address+length] != 0
                overlap = (a.mean(axis=0)>.1) == (b.mean(axis=0)>.1)
                density = float(overlap.mean())
                shared = np.isin(data[moving, 0], common).mean()
                if density >= .58 and (shared > .2 or density > .75):
                    peers.append((address-base, density + .25*shared))
            for stride in range(max(8, dx+2, dy+2), 257):
                aligned = [(d, weight) for d, weight in peers if d % stride == 0 and d//stride < 128]
                if not aligned:
                    continue
                spans = []
                for location in [base]+[base+d for d, _ in aligned]:
                    active = np.flatnonzero(present[location-start:location-start+192] > .005)
                    # A long empty interval marks the likely end of a record.
                    breaks = np.flatnonzero(np.diff(active) > 24)
                    if len(active):
                        spans.append(active[breaks[0]]+1 if len(breaks) else active[-1]+1)
                span = int(np.median(spans)) if spans else 0
                if stride < span:
                    continue
                score = sum(weight for _, weight in aligned) + .5*span/stride + .25*present[base-start]
                results.append(dict(entry(base, score), stride=stride, x=dx, y=dy,
                                    slots=[d//stride for d, _ in aligned]))
        return sorted(results, key=lambda value: -value["score"])[:12]

    def analyze(self):
        positions = self.positions()
        cameras = self.cameras()
        px, py = [int(np.argmax(values)) for values in positions]
        camx = int(np.argmax(cameras[0]))
        pose, timer = self.animation(px)
        for vector in (*positions, *cameras):
            if vector.max() > .75:
                peak = int(np.argmax(vector))
                timer[peak:peak+2] *= .2
        if timer.max() > .4:
            pose *= 1+.14*np.exp(-np.abs(np.arange(self.size)-np.argmax(timer))/3)
        rooms, chapter, dimensions, tables = self.maps(camx)
        for session, signature in zip(self.sessions, map_signatures(dimensions, tables)):
            session["map"] = signature
        return {"sessions": self.sessions, "rankings": {
            "x": rank(positions[0], word=True), "y": rank(positions[1], word=True),
            "camera_x": rank(cameras[0], word=True), "camera_y": rank(cameras[1], word=True),
            "pose": rank(pose), "timer": rank(timer), "actor_table": self.actor_table(px, py),
            "room": rooms, "chapter": chapter, "map_dimensions": dimensions, "map_pages": tables}}

#pragma once
// Rotate in the plane of the two directions, retaining the original
// roll of each joint. Motions here are small, far from antiparallel.
inline Mat GatoDuel::reach(Mat m, V anchor, V from, V to, V offset) {
    V a = unit(from - anchor), b = unit(to - anchor), axis = cross(a, b);
    float k = 1.f / max(1.e-4f, 1.f + dot(a, b));
    auto turn = [&](V x) {
        V p = cross(axis, x);
        return x + p + cross(axis, p) * k;
    };
    return {turn(m.x), turn(m.y), turn(m.z), anchor + offset + turn(m.p - anchor)};
}
inline V GatoDuel::settleWrist(PoseSolver& actor, V hand, V target) {
    auto& arm = actor.world[5];
    auto& forearm = actor.world[7];
    V shoulder = arm.pt(actor.pivot[5].pos);
    V elbow = forearm.pt(actor.pivot[7].pos);
    float first = lengthV(elbow - shoulder), second = lengthV(hand - elbow);
    V toward = unit(target - shoulder);
    float d = clamp(lengthV(target - shoulder), abs(first - second) + .001f, first + second - .001f);
    float along = (first * first - second * second + d * d) / (2 * d);
    V line = unit(hand - shoulder);
    V pole = elbow - shoulder - line * dot(elbow - shoulder, line);
    pole = unit(pole - toward * dot(pole, toward));
    if (dot(pole, pole) < .5f)
        return hand;
    V joint = shoulder + toward * along + pole * sqrtf(max(.0f, first * first - along * along));
    V end = shoulder + toward * d;
    arm = reach(arm, shoulder, elbow, joint);
    forearm = reach(forearm, elbow, hand, end - (joint - elbow), joint - elbow);
    return end;
}
inline void GatoDuel::crono(PoseSolver& actor, const PackFrame& frame, Constants& c) {
    auto& a = actor.person[0];
    const auto& k = f.field[c.descriptor->heroSlot];
    int dir[] = {180, 0, -90, 90};
    int angle = dir[k.facing & 3];
    auto& part = actor.world;
    for (int i = 1; i < 64; ++i)
        part[i] = hide();
    actor.source.duvet = false;
    actor.source.at[0] = {-1, float(k.x + f.sx), float(k.y + f.sy), angle, true, int(k.action), false};
    actor.tick(0, frame, first, dt);
    if (duel)
        a.point = hero;
    hero = a.point;
    actor.human(0, frame);
    const float sc = .845f;
    if (!duel || stance <= .003f)
        footwork.ready = false;
    // The battle stance opens the shoulders towards the camera. The head
    // then tracks the other actor independently of the swinging sword.
    if (duel && stance > .003f) {
        float w = stance;
        float h = heading(robot - hero);
        if (h > 0)
            h -= 360;
        float angleTarget = fmodf(h + 752.f + 7.2f * wind - 19.6f * arc, 360.f);
        float az = a.yaw + angleDelta(a.yaw, angleTarget) * w;
        az += cheer * 66.5f + fall * 77.f;
        float recoil = 1.09f * incoming + .58f * lagHit;
        float relaxed = (1 - sat(wind + arc + back + drive + hop + lunge + cheer + fall + incoming + raise));
        float settle = pulse(wince, 3, 7, 8, 16);
        float prep = attack.on ? pulse(attack.time, 1, 12, 15, 25) : 0;
        float brace = smooth(.21f, .91f, stance) * (1 - fall);
        float footYaw = a.yaw + angleDelta(a.yaw, h + 32) * w + cheer * 66.5f + fall * 77;
        Mat stanceSpace = transform(hero, {0, 0, footYaw});
        float width = mix(4.15f, 3.04f, cheer);
        float depth = 2.3f * (1 - cheer);
        footwork.update(stanceSpace.pt({-width, depth - .86f, 0}), stanceSpace.pt({width, -depth - .86f, 0}),
                        hero - before, jump, first || w < .74f || cheer > .02f || fall > .01f, dt);
        float side = critical ? smooth(13, 22, hitTime) * (slashes == 1 ? 2.f : 0.f) - 1.f : 1.f;
        if (critical && slashes >= 2)
            side = 1;
        side = mix(1, side, flourish);
        V p = hero + unit(hero - robot) * recoil;
        part[0] = transform(p, {0, 0, az}, {sc, sc, sc});
        float low =
            w * mix(1.37f + .61f * breath + wind * 2.87f + 1.37f * landing + 2.16f * back + .41f * incoming,
                    12.02f, fall);
        low += brace * (.69f * relaxed + .91f * prep + .98f * settle + .66f * cheer);
        float plant = brace * relaxed * cosf(n * .041f + .5f);
        float delay = lagArc - arc;
        float tension = lagWind - wind;
        float twist = side * (32.f * wind - 32.5f * arc);
        float bend = 10.2f + 5.33f * wind + 15.f * back - 23.f * incoming + 3.76f * breath - 7 * cheer +
                     10 * drive - 9 * hop;
        actor.bone(
            1, {(-3.f - 4.2f * back) * w + -fall * 91.f, (-3.1f + 3.6f * arc) * w, (-9.f + twist * .25f) * w},
            {(.4f + side * wind * .96f + .38f * plant) * w,
             (-1.f + 2.2f * wind - 2.45f * arc + .49f * prep + .36f * plant) * w, jump - low});
        actor.bone(2,
                   {(bend + 4.1f * prep + 4.7f * settle) * w, (3.f - 6 * arc + 6.8f * incoming) * w,
                    (8.f + twist * .82f + 4.f * breath) * w},
                   {0, 0, .12f * breath});
        actor.bone(3, {-13.1f - 9.9f * w - bend * .56f * w - 6.2f * incoming - 6.8f * lagHit + 14.8f * fall -
                           6.1f * prep - 3.1f * delay,
                       -2.69f + 4 * side * arc + 2 * breath,
                       (-26.f - twist * .77f + 6 * incoming - 7.2f * lagArc - 2.1f * plant) * w});
        for (int i = 0; i < 2; i++) {
            float s = i ? 1.f : -1.f;
            float upper = i ? -28.f + 24 * wind + 55 * back : -30.f - 47 * wind - 44 * arc;
            float elbow = i ? -49.f + 21 * arc - 17 * wind : -53.f - 35 * wind + 49 * arc;
            float spread = i ? 21.f + 32.f * back + 25.f * wind : 18.f + wind * 38.f + 13 * arc;
            float turn = i ? -20 * wind + 19.f * back : -43.f * wind - 3 * arc;
            if (!i) {
                upper -= 44.f * wind * flourish;
                turn += 40.f * wind * flourish;
            }
            if (i) {
                upper += 22.6f * drive - 23.6f * hop + 12.4f * delay + 11.6f * tension - 7.3f * lagHit;
                elbow += 11.5f * (lagDrive - drive + hop) + 5.4f * plant;
                turn += 10.f * lagWind - 11.f * lagArc;
            }
            upper -= i ? 14 * incoming : 21 * incoming;
            upper = mix(upper, i ? 6.f : -139.f - 9.f * breath, cheer);
            upper = mix(upper, 11.f, fall);
            elbow = mix(elbow, i ? -8.f : -12.f, cheer);
            elbow = mix(elbow, -17.f, fall);
            spread += 33 * incoming + 17 * fall;
            if (!i)
                turn -= 21 * cheer;
            actor.bone(5 + i, {mix(-3.f, upper, w), -s * mix(5.f, spread, w), s * 4.f + turn * w});
            actor.bone(7 + i, {mix(-12.f, elbow, w), s * 3, 0});
            float flying = smooth(0.f, 1.34f, jump);
            float footLift = footwork.legs[i].lift;
            float tuck = (i ? drive * 3.28f + hop * .48f : hop * 3.39f + drive * .6f);
            float pitch = (i ? -6.f * drive + 22 * hop : 31 * drive - 8 * hop) + (i ? 0.f : 13.f * back) +
                          footLift * 3.6f;
            float height = sc * (actor.pivot[13 + i].pos.z + Steps::soleRise(pitch) + jump);
            V sole = footwork.legs[i].point;
            V loose = stanceSpace.pt({s * (4.37f + .54f * flying),
                                      -1 - s * 2.62f - s * 3.18f * drive + s * 2.97f * hop - 1.82f * arc, 0});
            sole = lerp(sole, loose, flying);
            sole.z = height + tuck + (1 - flying) * footLift;
            // Settle into the starting pose and fold the knees on a
            // knockdown, without unparenting the shin from the thigh.
            V rest = part[0].pt(actor.pivot[13 + i].pos);
            sole = lerp(rest, sole, smooth(0, .85f, w));
            V down = part[1].pt(actor.pivot[13 + i].pos);
            sole = lerp(sole, down, fall);
            Footwork::place(actor, i, sole, footYaw, pitch - 82 * fall, sc);
        }
        actor.bone(15, {-.7f * breath - 16 * back - 21 * lagHit + 10 * lagDrive, twist * .31f,
                        15 * lagArc - 11 * lagWind + 2 * sinf(n * .23f)});
        actor.bone(61, {6 + 22 * lagArc + 13 * lagWind - 9 * lagHit + 15 * (drive - lagDrive - hop),
                        4 * pace + 7.f * back, -twist * .32f + 7 * pace + 19 * (delay - tension)});
        actor.eyes(4, 16, max(a.blink, max(fall, incoming - .13f)));
        part[59] = part[60] = hide();
        actor.bone(incoming > .27f || arc > .65f || cheer > .59f ? 60 : 59);
        V hand = part[7].pt({-6.77f, -2.14f, 16.14f});
        V edge = {-.48f - 1.f * wind + side * .91f * arc, -.84f + .58f * wind - .34f * arc,
                  .46f + 1.27f * wind - 1.12f * arc + .69f * cheer};
        edge.y += .86f * wind * flourish;
        float guard = (1 - smooth(61, 85, lengthV(robot - hero))) * (1 - sat(wind + arc + cheer));
        // Let the blade travel outside the elbow on the way back to
        // guard. A straight interpolation would cross the front cover.
        float returnArc = pulse(cutTime, 8, 15, 19, 29) * (1 - highCut);
        edge.x -= 1.24f * returnArc;
        edge.z += .79f * guard - .11f * incoming;
        edge.x -= guard * (.18f + 1.31f * raise);
        edge.y += guard * .52f * raise;
        if (fall > .01f)
            edge.z = mix(edge.z, 0, fall);
        // Open the silhouette away from Gato on the victory salute.
        V blade = unit(lerp(unit(part[0].dir(edge)), unit(V{-.31f + .04f * pace, .098f, 1.f}),
                            smooth(.15f, .72f, cheer)));
        if (contactBlend > .001f) {
            // The shoulder pose supplies the reach. Aim the wrist at
            // the moving hatch just through the contact interval.
            // Match the outside of the enamel even on a different
            // turn, with a different stance and breathing phase.
            V axis = hit - hand;
            float r = lengthV(axis) - 31.794f * sc;
            float fix = contactBlend * (1 - smooth(0, r > 0 ? 1.f : 2.16f, sweepTime));
            hand = settleWrist(actor, hand, hand + unit(axis) * (clamp(r, -2.f, 2.f) * fix));
            V towards = hit - hand;
            towards.z -= clamp(sweepTime, -4.1f, 4.1f) * mix(3.53f, 2.2f, highCut);
            // The carved tip curves away from the local Z axis.
            if (lengthV(towards) > 2.5f) {
                V guide = part[0].dir({1, 0, .15f});
                V aim = unit(towards);
                for (int i = 0; i < 2; i++)
                    aim = unit(towards - basis(aim, guide).x * (1.66f * sc));
                blade = unit(lerp(blade, aim, contactBlend));
            }
        }
        Mat prop = basis(blade, part[0].dir({1, 0, .15f}));
        float size = sc * smooth(.18f, .79f, w) * (1 - smooth(.45f, .81f, fall));
        prop.p = hand;
        part[17] = prop * transform({}, {}, {size, size, size});
        hilt = part[17].pt({0, 0, 4.46f});
        tip = part[17].pt({1.7f, 0, 31.5f});
        leftHand = part[8].pt({6.77f, -2.14f, 16.14f});
        float sheath = smooth(.11f, .61f, stance) * (1 - smooth(.19f, .39f, fall));
        if (sheath > .005f)
            part[18] = part[1] * transform({4.63f, 1.03f, 18.16f},
                                           {-106.8f + 2.8f * lagArc + 1.7f * lagHit, -3,
                                            -8 + 3.1f * (lagDrive - drive)},
                                           {sheath, sheath, sheath});
    }
    for (int i = 1; i <= 18; ++i)
        c.put(i, part[i]);
    for (int i = 59; i <= 61; ++i)
        c.put(i, part[i]);
    c.contact(0, hero, 56);
    // Additional transforms are contact points, not renderable joints.
    for (int i = 0; i < 2; i++) {
        V at = part[13 + i].pt({i ? 2.81f : -2.81f, -1.27f, .17f});
        soles[i] = at;
        c.contact(3 + i, at, 50 + i);
    }
}

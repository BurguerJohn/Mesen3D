"""Export image materials to UV atlases, keeping paint and MQ's baked colors."""
import numpy as np

from sdk import msh4
from .binding import read_values


def srgb(linear):
    value = np.clip(np.asarray(linear, dtype=np.float32), 0, 1)
    return np.where(value <= .0031308, 12.92*value, 1.055*value**(1/2.4)-.055)


def linear_rgb(encoded):
    return np.where(encoded <= .04045, encoded/12.92, ((encoded+.055)/1.055)**2.4)


def image_size(node, mesh):
    image = node.image
    if not image or min(image.size) == 0 or image.channels not in (3, 4):
        raise ValueError(f"{mesh.name} · imagem ausente ou inválida no material.")
    width, height = image.size
    if width*height > 64_000_000:
        raise ValueError(f"{image.name} · textura grande demais para assar em memória.")
    return width, height


def coordinates(node, mesh, loops):
    layer = mesh.uv_layers.active
    coordinates = node.inputs["Vector"]
    if coordinates.is_linked:
        source = coordinates.links[0].from_node
        if source.type == "UVMAP":
            layer = mesh.uv_layers.get(source.uv_map) if source.uv_map else layer
        elif source.type != "TEX_COORD" or coordinates.links[0].from_socket.name != "UV":
            raise ValueError(f"{mesh.name} · use mapeamento UV direto para a textura.")
    if layer is None:
        raise ValueError(f"{mesh.name} · a textura precisa de um mapa UV.")
    uv = read_values(layer.data, "uv", 2)[loops]
    if not np.isfinite(uv).all():
        raise ValueError(f"{mesh.name} · coordenada UV não finita.")
    return uv


def texture(node, mesh, loops):
    image = node.image
    width, height = image_size(node, mesh)
    uv = coordinates(node, mesh, loops)
    colors = np.empty(width * height * image.channels, np.float32)
    image.pixels.foreach_get(colors)
    pixels = colors.reshape(height, width, image.channels)[:, :, :3]
    size = np.array([width, height])
    point = uv * size - .5
    if node.extension == "MIRROR":
        point = (1-np.abs(np.mod(uv, 2)-1)) * size - .5

    def sample(corners):
        if node.extension == "REPEAT":
            corners = np.mod(corners, size)
        else:
            corners = np.clip(corners, 0, size-1)
        return pixels[corners[:, 1], corners[:, 0]]

    if node.interpolation == "Closest":
        return srgb(sample(np.floor(point+.5).astype(np.int64)))
    base = np.floor(point).astype(np.int64)
    u, v = (point-base).T[:, :, None]
    bottom = sample(base)*(1-u) + sample(base+(1, 0))*u
    top = sample(base+(0, 1))*(1-u) + sample(base+1)*u
    return srgb(bottom*(1-v)+top*v)


def paint(mesh, layer, loops, vertices):
    if layer is None:
        raise ValueError(f"{mesh.name} · falta a camada de cores referenciada pelo material.")
    color = read_values(layer.data, "color_srgb", 4)
    return color[vertices[loops] if layer.domain == "POINT" else loops, :3]


def material_colors(mesh, material, loops, vertices, fallback=None):
    layer = mesh.color_attributes.get("Paint") or mesh.color_attributes.active_color
    if not material:
        return paint(mesh, layer, loops, vertices) if layer else (.75, .75, .75)
    if material.use_nodes:
        shader = next((node for node in material.node_tree.nodes if node.type == "BSDF_PRINCIPLED"), None)
        if not shader:
            raise ValueError(f"{material.name} · use Principled BSDF com cor, Paint ou uma imagem.")
        base = shader.inputs["Base Color"]
        if base.is_linked:
            node = base.links[0].from_node
            if node.type == "TEX_IMAGE":
                return texture(node, mesh, loops)
            if node.type in ("VERTEX_COLOR", "ATTRIBUTE"):
                name = getattr(node, "layer_name", None) or getattr(node, "attribute_name", None)
                selected = mesh.color_attributes.get(name) if name else layer
                if selected is None and name == "Paint" and fallback is not None:
                    # A remesh can erase Paint without removing the study's material.
                    if layer is None:
                        print(f"{mesh.name} · Paint ausente após remalha. Usando a cor da peça.")
                        return fallback
                    selected = layer
                return paint(mesh, selected, loops, vertices)
            if node.type == "RGB":
                return srgb(node.outputs[0].default_value[:3])
            raise ValueError(f"{material.name} · conecte uma textura ou cor diretamente à cor base.")
        return srgb(base.default_value[:3])
    return srgb(material.diffuse_color[:3])


def loop_colors(obj, mesh, vertices):
    indices = read_values(mesh.polygons, "material_index", dtype=np.int32).ravel()
    indices = np.repeat(indices, read_values(mesh.polygons, "loop_total", dtype=np.int32).ravel())
    output = np.empty((len(vertices), 3), np.float32)
    for index in np.unique(indices):
        loops = np.flatnonzero(indices == index)
        material = obj.material_slots[index].material if index < len(obj.material_slots) else None
        output[loops] = material_colors(mesh, material, loops, vertices, obj.get("m3d_paint_base"))
    if not np.isfinite(output).all():
        raise ValueError(f"{mesh.name} · cor não finita.")
    return np.rint(np.clip(output, 0, 1)*255).astype(np.uint8)


def image_pixels(node, mesh, limit, *, mask=False):
    """Blender pixels and the runtime both use v=0 for the first (bottom) row."""
    width, height = image_size(node, mesh)
    image = node.image
    pixels = np.empty((height, width, image.channels), np.float32)
    image.pixels.foreach_get(pixels.ravel())
    if not np.isfinite(pixels).all():
        raise ValueError(f"{image.name} · a imagem contém valores não finitos.")
    if mask and not image.colorspace_settings.is_data:
        raise ValueError(f"{image.name} · defina a máscara como Non-Color.")
    # Byte-backed images expose encoded pixels. Float buffers are scene-linear.
    encoded = not mask and not image.is_float and image.colorspace_settings.name == "sRGB"
    if max(width, height) > limit:
        if encoded:
            pixels[:, :, :3] = linear_rgb(pixels[:, :, :3])
            encoded = False
        scale = limit / max(width, height)
        size = (max(1, round(height * scale)), max(1, round(width * scale)))
        # Preserve integer material IDs. Average linear albedo before encoding sRGB.
        for axis, target in enumerate(size):
            borders = np.linspace(0, pixels.shape[axis], target+1, dtype=int)
            if mask:
                pixels = np.take(pixels, (borders[1:]+borders[:-1])//2, axis=axis)
            else:
                pixels = np.add.reduceat(pixels, borders[:-1], axis=axis)
                pixels /= np.diff(borders).reshape((-1, 1, 1) if axis == 0 else (1, -1, 1))
        height, width = size
    rgba = np.full((height, width, 4), 255, np.uint8)
    rgb = pixels[:, :, :3]
    rgba[:, :, :3] = np.rint(255 * (np.clip(rgb, 0, 1) if mask or encoded else srgb(rgb)))
    if image.channels == 4:
        rgba[:, :, 3] = np.rint(255 * np.clip(pixels[:, :, 3], 0, 1))
    return width, height, rgba.tobytes()


def maps(material, mesh, loops, cache):
    if not material or not material.node_tree:
        return None
    nodes = material.node_tree.nodes
    shader = next((n for n in nodes if n.type == "BSDF_PRINCIPLED"), None)
    if not shader or not shader.inputs["Base Color"].is_linked:
        return None
    node = shader.inputs["Base Color"].links[0].from_node
    if node.type != "TEX_IMAGE":
        return None
    mask = next((n for n in nodes if n.type == "TEX_IMAGE" and
                 (n.name == "M3D_MASK" or n.label == "M3D_MASK")), None)
    uv = coordinates(node, mesh, loops)
    if mask and not np.array_equal(uv, coordinates(mask, mesh, loops)):
        raise ValueError(f"{material.name} · máscara e albedo devem usar o mesmo mapa UV.")
    # ID properties edited in the Blender sidebar need not invalidate the
    # evaluated material when its shader graph has stayed the same.
    limit = material.original.get("m3d_resolution", 1024)
    if type(limit) is not int or not 1 <= limit <= msh4.MAX_EDGE:
        raise ValueError(f"{material.name} · m3d_resolution deve estar entre 1 e {msh4.MAX_EDGE}.")
    if node.extension not in msh4.ADDRESS or node.projection != "FLAT":
        raise ValueError(f"{material.name} · use imagem plana com Extend, Repeat ou Mirror.")
    key = (node.image, mask.image if mask else None, limit, node.extension)
    if key not in cache:
        width, height, rgb = image_pixels(node, mesh, limit)
        control = b""
        if mask:
            w, h, control = image_pixels(mask, mesh, limit, mask=True)
            if (w, h) != (width, height):
                raise ValueError(f"{material.name} · albedo e máscara precisam da mesma resolução.")
        atlas = msh4.Atlas(width, height, rgb, control, msh4.ADDRESS.index(node.extension))
        atlas.validate()
        cache[key] = atlas
    return uv, cache[key]


def surface_colors(obj, mesh, vertices, role, cache):
    """Retain material boundaries independently of point sharing and skinning."""
    polygons = read_values(mesh.polygons, "material_index", dtype=np.int32).ravel()
    indices = np.repeat(polygons, read_values(mesh.polygons, "loop_total", dtype=np.int32).ravel())
    colors = np.ones((len(vertices), 3), np.float32)
    slots = np.empty(len(vertices), np.uint32)
    uv = None
    surfaces = {}
    for index in np.unique(indices):
        loops = np.flatnonzero(indices == index)
        material = obj.material_slots[index].material if index < len(obj.material_slots) else None
        mapped = maps(material, mesh, loops, cache)
        if mapped:
            if uv is None:
                uv = np.zeros((len(vertices), 2), "<f4")
            uv[loops], atlas = mapped
        else:
            atlas = None
            colors[loops] = material_colors(mesh, material, loops, vertices, obj.get("m3d_paint_base"))
        slots[loops] = surfaces.setdefault(msh4.Surface(role, atlas), len(surfaces))
    if not np.isfinite(colors).all():
        raise ValueError(f"{mesh.name} · cor não finita.")
    return np.rint(np.clip(colors, 0, 1)*255).astype(np.uint8), uv, tuple(surfaces), slots


def study_material(atlas):
    """Round-trip the UV images into an editable, self-contained Blender study."""
    import bpy
    material = bpy.data.materials.new("M3D · Atlas")
    if not material.node_tree:
        material.use_nodes = True
    material["m3d_resolution"] = max(atlas.width, atlas.height)
    graph = material.node_tree
    shader = graph.nodes.get("Principled BSDF")
    for name, values in (("Albedo", atlas.albedo), ("M3D_MASK", atlas.mask)):
        if not values:
            continue
        control = name == "M3D_MASK"
        image = bpy.data.images.new(name, width=atlas.width, height=atlas.height, alpha=True,
                                    is_data=control)
        image.colorspace_settings.name = "Non-Color" if control else "sRGB"
        image.pixels.foreach_set(np.frombuffer(values, np.uint8).astype(np.float32)/255)
        image.update()
        image.pack()
        node = graph.nodes.new("ShaderNodeTexImage")
        node.image = image
        node.label = node.name = name
        node.extension = msh4.ADDRESS[atlas.address]
        node.location = (-520, -130 if control else 200)
        if not control:
            graph.links.new(node.outputs["Color"], shader.inputs["Base Color"])
            graph.links.new(node.outputs["Alpha"], shader.inputs["Alpha"])
            albedo = node
    graph.nodes.active = albedo
    return material

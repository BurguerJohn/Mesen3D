"""Sample simple Blender materials, point/corner paints and image textures in sRGB."""
import numpy as np

from .binding import read_values


def srgb(linear):
    value = np.clip(np.asarray(linear, dtype=np.float32), 0, 1)
    return np.where(value <= .0031308, 12.92*value, 1.055*value**(1/2.4)-.055)


def texture(node, mesh, loops):
    image = node.image
    if not image or min(image.size) == 0 or image.channels not in (3, 4):
        raise ValueError(f"{mesh.name} · imagem ausente ou inválida no material.")
    width, height = image.size
    if width*height > 64_000_000:
        raise ValueError(f"{image.name} · textura grande demais para assar em memória.")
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

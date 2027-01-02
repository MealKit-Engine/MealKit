"""MealKit sample model generator: makes glTF 2.0 binaries (.glb) with only the standard library.

    python tools/make_sample_models.py            -> assets/models/{tree,rock,ring}.glb, models/props/{crate,fence,style_*,break_*}.glb

tree/rock/ring use only material colors without vertex colors (used by scenes and fixed recordings; changing them changes the content hash), crate/fence are texture
examples (glTF PBR: base color/normal/metal-roughness textures, alpha mask. assets/scenes/materials.scene, graphics regression tests).
break_crate/break_wall are cut into pieces (custom property mealkit_piece, assets/scenes/break.scene).

Saved with glTF rules (right-handed, y up, front face = counterclockwise). MealKit converts to left-handed when loading.
"""

import json
import math
import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "samples", "sandbox", "assets", "models")


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def normalize(v):
    length = math.sqrt(dot(v, v)) or 1.0
    return (v[0] / length, v[1] / length, v[2] / length)


class Part:
    """A group of triangles using one material (color) = one glTF primitive."""

    def __init__(self, color):
        self.color = color
        self.positions = []
        self.normals = []
        self.indices = []

    def flat_triangle(self, a, b, c, inside):
        """Faceted triangles. Winding is fixed to face outward relative to inside (a point inside the object)."""
        n = cross(sub(b, a), sub(c, a))
        centroid = ((a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3, (a[2] + b[2] + c[2]) / 3)
        if dot(n, sub(centroid, inside)) < 0:
            b, c = c, b
            n = (-n[0], -n[1], -n[2])
        n = normalize(n)
        base = len(self.positions)
        for p in (a, b, c):
            self.positions.append(p)
            self.normals.append(n)
        self.indices += [base, base + 1, base + 2]


def write_glb(path, name, parts):
    blob = bytearray()
    views, accessors, materials, primitives = [], [], [], []

    def add_view(data, target):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": target})
        blob.extend(data)
        return len(views) - 1

    for i, part in enumerate(parts):
        flat_pos = [c for p in part.positions for c in p]
        flat_nrm = [c for n in part.normals for c in n]
        pos_view = add_view(struct.pack("<%df" % len(flat_pos), *flat_pos), 34962)
        lo = [min(p[k] for p in part.positions) for k in range(3)]
        hi = [max(p[k] for p in part.positions) for k in range(3)]
        accessors.append({"bufferView": pos_view, "componentType": 5126, "count": len(part.positions),
                          "type": "VEC3", "min": lo, "max": hi})
        pos_acc = len(accessors) - 1
        nrm_view = add_view(struct.pack("<%df" % len(flat_nrm), *flat_nrm), 34962)
        accessors.append({"bufferView": nrm_view, "componentType": 5126, "count": len(part.normals), "type": "VEC3"})
        nrm_acc = len(accessors) - 1
        idx_view = add_view(struct.pack("<%dH" % len(part.indices), *part.indices), 34963)
        accessors.append({"bufferView": idx_view, "componentType": 5123, "count": len(part.indices), "type": "SCALAR"})
        idx_acc = len(accessors) - 1
        materials.append({"name": "%s_%d" % (name, i),
                          "pbrMetallicRoughness": {"baseColorFactor": list(part.color) + [1.0],
                                                   "metallicFactor": 0.0, "roughnessFactor": 0.9}})
        primitives.append({"attributes": {"POSITION": pos_acc, "NORMAL": nrm_acc}, "indices": idx_acc,
                           "material": len(materials) - 1})

    while len(blob) % 4:
        blob.append(0)
    gltf = {
        "asset": {"version": "2.0", "generator": "MealKit make_sample_models.py"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": name}],
        "meshes": [{"name": name, "primitives": primitives}], "materials": materials,
        "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accessors,
    }
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    js += b" " * ((4 - len(js) % 4) % 4)
    total = 12 + 8 + len(js) + 8 + len(blob)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        f.write(struct.pack("<II", len(blob), 0x004E4942))
        f.write(blob)
    tris = sum(len(p.indices) for p in parts) // 3
    print("wrote %s (%d triangles, %d bytes)" % (os.path.relpath(path, ROOT), tris, total))


def ring_points(radius, y, sides, phase=0.0):
    return [(radius * math.cos(phase + 2 * math.pi * i / sides), y, radius * math.sin(phase + 2 * math.pi * i / sides))
            for i in range(sides)]


def make_tree():
    trunk = Part((0.30, 0.17, 0.08))
    sides = 7
    bottom, top = ring_points(0.18, 0.0, sides), ring_points(0.14, 1.4, sides)
    inside = (0.0, 0.7, 0.0)
    for i in range(sides):
        j = (i + 1) % sides
        trunk.flat_triangle(bottom[i], bottom[j], top[j], inside)
        trunk.flat_triangle(bottom[i], top[j], top[i], inside)
    leaves = Part((0.12, 0.40, 0.10))
    for base_y, radius, height, phase in ((1.0, 1.1, 1.6, 0.0), (1.9, 0.8, 1.3, 0.4)):
        base = ring_points(radius, base_y, 9, phase)
        apex = (0.0, base_y + height, 0.0)
        center = (0.0, base_y, 0.0)
        inside = (0.0, base_y + height * 0.3, 0.0)
        for i in range(9):
            j = (i + 1) % 9
            leaves.flat_triangle(base[i], base[j], apex, inside)
            leaves.flat_triangle(base[i], base[j], center, inside)
    write_glb(os.path.join(OUT_DIR, "tree.glb"), "tree", [trunk, leaves])


def make_rock():
    t = (1 + math.sqrt(5)) / 2
    verts = [normalize(v) for v in [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t),
                                    (0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]]
    faces = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2),
             (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11),
             (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    for _ in range(2):  # subdivide an icosahedron twice for 320 faces
        cache, new_faces = {}, []

        def midpoint(a, b):
            key = (min(a, b), max(a, b))
            if key not in cache:
                verts.append(normalize(tuple((verts[a][k] + verts[b][k]) / 2 for k in range(3))))
                cache[key] = len(verts) - 1
            return cache[key]

        for a, b, c in faces:
            ab, bc, ca = midpoint(a, b), midpoint(b, c), midpoint(c, a)
            new_faces += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        faces = new_faces
    # Deterministic bumpiness (integer hash instead of random numbers)
    shaped = []
    for i, v in enumerate(verts):
        h = ((i * 2654435761) & 0xFFFFFFFF) / 0xFFFFFFFF
        r = 0.82 + 0.3 * h
        shaped.append((v[0] * r * 1.25, v[1] * r * 0.8 + 0.6, v[2] * r))
    rock = Part((0.42, 0.40, 0.37))
    for a, b, c in faces:
        rock.flat_triangle(shaped[a], shaped[b], shaped[c], (0.0, 0.6, 0.0))
    write_glb(os.path.join(OUT_DIR, "rock.glb"), "rock", [rock])


def make_ring():
    """An upright ring (torus). Smooth normals, 3072 triangles → for LOD tests."""
    ring = Part((0.85, 0.60, 0.12))
    major, minor, seg_u, seg_v = 1.0, 0.3, 64, 24
    lift = major + minor
    grid = []
    for i in range(seg_u):
        u = 2 * math.pi * i / seg_u
        row = []
        for j in range(seg_v):
            v = 2 * math.pi * j / seg_v
            cx, cy = major * math.cos(u), major * math.sin(u)
            nx, ny, nz = math.cos(v) * math.cos(u), math.cos(v) * math.sin(u), math.sin(v)
            ring.positions.append((cx + minor * nx, cy + minor * ny + lift, minor * nz))
            ring.normals.append((nx, ny, nz))
            row.append(len(ring.positions) - 1)
        grid.append(row)
    for i in range(seg_u):
        for j in range(seg_v):
            a, b = grid[i][j], grid[(i + 1) % seg_u][j]
            c, d = grid[(i + 1) % seg_u][(j + 1) % seg_v], grid[i][(j + 1) % seg_v]
            for tri in ((a, b, c), (a, c, d)):
                p0, p1, p2 = (ring.positions[k] for k in tri)
                n = cross(sub(p1, p0), sub(p2, p0))
                if dot(n, ring.normals[tri[0]]) < 0:  # so the outside is counterclockwise
                    tri = (tri[0], tri[2], tri[1])
                ring.indices += list(tri)
    write_glb(os.path.join(OUT_DIR, "ring.glb"), "ring", [ring])


# ---------------------------------------------------------------- Texture examples (crate, fence)

def png_bytes(width, height, pixel):
    """Makes an RGBA PNG from pixel(x, y) -> (r, g, b, a) 0..255 (uses only zlib)."""
    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):
            rows.extend(bytes(pixel(x, y)))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


def hash01(x, y, seed):
    """A fixed 0..1 value per coordinate (wood grain noise)."""
    h = (x * 374761393 + y * 668265263 + seed * 2147483647) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0


def crate_textures(size=256):
    """Wooden planks + metal frame. Base color, normals (plank grooves/frame bevels), metal-roughness (G = roughness, B = metal)."""
    border = size // 10
    plank = size // 4

    def frame(x, y):
        return min(x, y, size - 1 - x, size - 1 - y) < border

    def base(x, y):
        if frame(x, y):
            v = 150 + int(20 * hash01(x, y, 3))
            return (v, v, v + 8, 255)
        grain = 0.8 + 0.2 * math.sin(y * 0.22 + 0.6 * math.sin(x * 0.15) + 6 * hash01(x // 64, 0, 1))
        v = 0.85 + 0.15 * hash01(x, y, 2)
        return (int(170 * grain * v), int(110 * grain * v), int(60 * grain * v), 255)

    def height(x, y):
        if frame(x, y):
            return 1.0
        groove = (x % plank)
        return 0.0 if groove < 3 else 0.5

    def normal(x, y):
        dx = height(min(x + 1, size - 1), y) - height(max(x - 1, 0), y)
        dy = height(x, min(y + 1, size - 1)) - height(x, max(y - 1, 0))
        n = normalize((-dx * 2.0, -dy * 2.0, 1.0))
        return (int((n[0] * 0.5 + 0.5) * 255), int((n[1] * 0.5 + 0.5) * 255), int((n[2] * 0.5 + 0.5) * 255), 255)

    def metal_rough(x, y):
        return (255, 90, 255, 255) if frame(x, y) else (255, 215, 0, 255)

    return png_bytes(size, size, base), png_bytes(size, size, normal), png_bytes(size, size, metal_rough)


def fence_texture(size=128):
    """Wire mesh: holes punched with an alpha mask."""
    cell = size // 8

    def pixel(x, y):
        wire = (x % cell) < 3 or (y % cell) < 3
        return (90, 95, 100, 255) if wire else (0, 0, 0, 0)

    return png_bytes(size, size, pixel)


def write_textured_glb(path, name, positions, normals, uvs, indices, material, images):
    """One mesh with position/normal/UV per vertex and one textured material. images: list of PNG bytes (in texture index order)."""
    blob = bytearray()
    views, accessors = [], []

    def add_view(data, target=None):
        while len(blob) % 4:
            blob.append(0)
        view = {"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)}
        if target:
            view["target"] = target
        views.append(view)
        blob.extend(data)
        return len(views) - 1

    def add_accessor(fmt, values, count, kind, comp=5126, extra=None):
        accessors.append(dict({"bufferView": add_view(struct.pack("<%d%s" % (len(values), fmt), *values),
                                                       34963 if fmt == "H" else 34962),
                               "componentType": comp, "count": count, "type": kind}, **(extra or {})))
        return len(accessors) - 1

    flat = [c for p in positions for c in p]
    lo = [min(p[k] for p in positions) for k in range(3)]
    hi = [max(p[k] for p in positions) for k in range(3)]
    pos = add_accessor("f", flat, len(positions), "VEC3", extra={"min": lo, "max": hi})
    nrm = add_accessor("f", [c for n in normals for c in n], len(normals), "VEC3")
    uv = add_accessor("f", [c for t in uvs for c in t], len(uvs), "VEC2")
    idx = add_accessor("H", indices, len(indices), "SCALAR", comp=5123)
    image_list = [{"bufferView": add_view(png), "mimeType": "image/png"} for png in images]
    while len(blob) % 4:
        blob.append(0)
    gltf = {
        "asset": {"version": "2.0", "generator": "MealKit make_sample_models.py"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": name}],
        "meshes": [{"name": name, "primitives": [{"attributes": {"POSITION": pos, "NORMAL": nrm, "TEXCOORD_0": uv},
                                                  "indices": idx, "material": 0}]}],
        "materials": [material], "images": image_list,
        "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}],
        "textures": [{"sampler": 0, "source": i} for i in range(len(images))],
        "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accessors,
    }
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    js += b" " * ((4 - len(js) % 4) % 4)
    total = 12 + 8 + len(js) + 8 + len(blob)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        f.write(struct.pack("<II", len(blob), 0x004E4942))
        f.write(blob)
    print("wrote %s (%d triangles, %d bytes)" % (os.path.relpath(path, ROOT), len(indices) // 3, total))


def make_crate():
    """A 1 m box, the whole texture on each face (glTF: right-handed, counterclockwise front faces)."""
    positions, normals, uvs, indices = [], [], [], []
    faces = [((1, 0, 0), (0, 0, -1)), ((-1, 0, 0), (0, 0, 1)), ((0, 1, 0), (1, 0, 0)),
             ((0, -1, 0), (1, 0, 0)), ((0, 0, 1), (1, 0, 0)), ((0, 0, -1), (-1, 0, 0))]
    for n, u in faces:
        v = cross(n, u)  # right-handed: if u × v = n, counterclockwise is the front face
        c = (n[0] * 0.5, n[1] * 0.5, n[2] * 0.5)
        base = len(positions)
        for su, sv, tu, tv in ((-1, -1, 0, 1), (1, -1, 1, 1), (1, 1, 1, 0), (-1, 1, 0, 0)):
            positions.append((c[0] + (u[0] * su + v[0] * sv) * 0.5, c[1] + (u[1] * su + v[1] * sv) * 0.5,
                              c[2] + (u[2] * su + v[2] * sv) * 0.5))
            normals.append(n)
            uvs.append((tu, tv))
        indices += [base, base + 1, base + 2, base, base + 2, base + 3]
    base_png, normal_png, mr_png = crate_textures()
    material = {"name": "crate", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 1.0,
                                                          "roughnessFactor": 1.0, "metallicRoughnessTexture": {"index": 2}},
                "normalTexture": {"index": 1}}
    out = os.path.join(OUT_DIR, "props")
    os.makedirs(out, exist_ok=True)
    write_textured_glb(os.path.join(out, "crate.glb"), "crate", positions, normals, uvs, indices, material,
                       [base_png, normal_png, mr_png])


def make_fence():
    """A 2 m wide, 1 m tall wire mesh panel (two faces front and back, alpha mask)."""
    positions, normals, uvs, indices = [], [], [], []
    for n in ((0, 0, 1), (0, 0, -1)):
        base = len(positions)
        x = 1.0 if n[2] > 0 else -1.0
        for px, py, tu, tv in ((-x, 0, 0, 1), (x, 0, 2, 1), (x, 1, 2, 0), (-x, 1, 0, 0)):
            positions.append((px, py, n[2] * 0.01))
            normals.append(n)
            uvs.append((tu, tv))
        indices += [base, base + 1, base + 2, base, base + 2, base + 3]
    material = {"name": "fence", "alphaMode": "MASK", "alphaCutoff": 0.5,
                "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0.8, "roughnessFactor": 0.4}}
    write_textured_glb(os.path.join(OUT_DIR, "props", "fence.glb"), "fence", positions, normals, uvs, indices, material,
                       [fence_texture()])


# ---------------------------------------------------------------- Style preset examples (outline/rim/wind/dissolve)
# Material features are glTF extras "mealkit_<key>" (same as the Blender add-on's custom properties). assets/scenes/styles.scene, graphics regression tests

def write_style_glb(path, name, parts):
    """parts: list of (positions, normals, indices, colors (RGBA or None), material). Multiple primitives in one mesh."""
    blob = bytearray()
    views, accessors, materials, primitives = [], [], [], []

    def add(data, target, count, kind, ctype=5126, extra=None):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": target})
        blob.extend(data)
        acc = {"bufferView": len(views) - 1, "componentType": ctype, "count": count, "type": kind}
        acc.update(extra or {})
        accessors.append(acc)
        return len(accessors) - 1

    for positions, normals, indices, colors, material in parts:
        flat = [c for p in positions for c in p]
        lo = [min(p[k] for p in positions) for k in range(3)]
        hi = [max(p[k] for p in positions) for k in range(3)]
        attrs = {"POSITION": add(struct.pack("<%df" % len(flat), *flat), 34962, len(positions), "VEC3", extra={"min": lo, "max": hi}),
                 "NORMAL": add(struct.pack("<%df" % (3 * len(normals)), *[c for n in normals for c in n]), 34962, len(normals), "VEC3")}
        if colors:
            attrs["COLOR_0"] = add(struct.pack("<%df" % (4 * len(colors)), *[c for col in colors for c in col]), 34962,
                                   len(colors), "VEC4")
        idx = add(struct.pack("<%dH" % len(indices), *indices), 34963, len(indices), "SCALAR", ctype=5123)
        materials.append(material)
        primitives.append({"attributes": attrs, "indices": idx, "material": len(materials) - 1})

    while len(blob) % 4:
        blob.append(0)
    gltf = {
        "asset": {"version": "2.0", "generator": "MealKit make_sample_models.py"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": name}],
        "meshes": [{"name": name, "primitives": primitives}], "materials": materials,
        "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accessors,
    }
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    js += b" " * ((4 - len(js) % 4) % 4)
    total = 12 + 8 + len(js) + 8 + len(blob)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        f.write(struct.pack("<II", len(blob), 0x004E4942))
        f.write(blob)
    tris = sum(len(p[2]) for p in parts) // 3
    print("wrote %s (%d triangles, %d bytes)" % (os.path.relpath(path, ROOT), tris, total))


def smooth_sphere(center, radius, rings=16, segments=24, squash=1.0):
    """A sphere with smooth normals (vertices aren't split so the outline hull doesn't crack). glTF front face = counterclockwise."""
    positions, normals, indices = [], [], []
    for r in range(rings + 1):
        theta = math.pi * r / rings
        for s in range(segments + 1):
            phi = 2 * math.pi * s / segments
            n = (math.sin(theta) * math.cos(phi), math.cos(theta), math.sin(theta) * math.sin(phi))
            positions.append((center[0] + radius * n[0], center[1] + radius * squash * n[1], center[2] + radius * n[2]))
            normals.append(normalize((n[0], n[1] / squash, n[2])))
    for r in range(rings):
        for s in range(segments):
            a = r * (segments + 1) + s
            b = a + segments + 1
            indices += [a, a + 1, b, a + 1, b + 1, b]
    return positions, normals, indices


def pbr(name, color, roughness=0.6, metallic=0.0, **extras):
    m = {"name": name, "pbrMetallicRoughness": {"baseColorFactor": list(color) + [1.0], "metallicFactor": metallic,
                                                "roughnessFactor": roughness}}
    if extras:
        m["extras"] = {"mealkit_" + k: v for k, v in extras.items()}
    return m


def make_styles():
    out = os.path.join(OUT_DIR, "props")
    os.makedirs(out, exist_ok=True)
    # Figure: body (outline + rim) + head (outline only, thick) — shows best under toon lighting
    body = smooth_sphere((0.0, 0.75, 0.0), 0.5, squash=1.4)
    head = smooth_sphere((0.0, 1.75, 0.0), 0.35)
    write_style_glb(os.path.join(out, "style_figure.glb"), "style_figure", [
        body + (None, pbr("figure_body", (0.85, 0.35, 0.25), outline=0.03, outlineColor=[0.05, 0.02, 0.02], rim=0.8,
                         rimColor=[1.0, 0.85, 0.6])),
        head + (None, pbr("figure_head", (0.95, 0.8, 0.6), roughness=0.4, outline=0.04)),
    ])
    # Grass: several thin blades, vertex alpha = wind strength (root 0 → tip 1). Two sheets front and back so both sides show
    positions, normals, indices, colors = [], [], [], []
    for i in range(14):
        h = ((i * 2654435761) & 0xFFFFFFFF) / 0xFFFFFFFF
        angle = 2 * math.pi * i / 14 + h
        x, z = 0.45 * math.cos(angle) * (0.3 + h), 0.45 * math.sin(angle) * (0.3 + h)
        side = (0.06 * math.cos(angle + math.pi / 2), 0.06 * math.sin(angle + math.pi / 2))
        height = 0.7 + 0.5 * h
        tip = (x + 0.15 * math.cos(angle), height, z + 0.15 * math.sin(angle))
        n = normalize((math.cos(angle), 0.3, math.sin(angle)))
        for flip in (1, -1):
            base = len(positions)
            positions += [(x - side[0], 0.0, z - side[1]), (x + side[0], 0.0, z + side[1]), tip]
            normals += [tuple(c * flip for c in n)] * 3
            colors += [(0.35, 0.75, 0.25, 0.0), (0.35, 0.75, 0.25, 0.0), (0.75, 0.95, 0.4, 1.0)]
            indices += [base, base + 1, base + 2] if flip == 1 else [base, base + 2, base + 1]
    write_style_glb(os.path.join(out, "style_grass.glb"), "style_grass", [
        (positions, normals, indices, colors, pbr("grass", (1.0, 1.0, 1.0), roughness=0.8, wind=0.12)),
    ])
    # Bead: dissolve (half vanished by the progress in the scene object's flags) + rim
    orb = smooth_sphere((0.0, 0.6, 0.0), 0.6)
    write_style_glb(os.path.join(out, "style_orb.glb"), "style_orb", [
        orb + (None, pbr("orb", (0.3, 0.45, 0.9), roughness=0.3, metallic=0.5, dissolve=0.08,
                        dissolveColor=[3.0, 1.2, 0.3], rim=0.6, rimColor=[0.6, 0.8, 1.0])),
    ])


def pool_grid(half=4.0, cells=8):
    """A flat square facing up (surface shader demos: the shader works in world space, so no uvs)."""
    positions, normals, indices = [], [], []
    for z in range(cells + 1):
        for x in range(cells + 1):
            # a little above the origin, so it doesn't fight with a floor it lies on (Look Dev's stand)
            positions.append((-half + 2 * half * x / cells, 0.02, -half + 2 * half * z / cells))
            normals.append((0.0, 1.0, 0.0))
    for z in range(cells):
        for x in range(cells):
            a = z * (cells + 1) + x
            b = a + cells + 1
            indices += [a, b, a + 1, a + 1, b, b + 1]
    return positions, normals, indices


def make_lava_crust(size=128):
    # A tiling gray noise for the lava surface shader's "data crust" parameter
    out = os.path.join(os.path.dirname(OUT_DIR), "textures")
    os.makedirs(out, exist_ok=True)

    def noise(x, y, cells):
        fx, fy = x * cells / size, y * cells / size
        ix, iy = int(fx), int(fy)
        tx, ty = fx - ix, fy - iy
        tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
        a, b = hash01(ix % cells, iy % cells, cells), hash01((ix + 1) % cells, iy % cells, cells)
        c, d = hash01(ix % cells, (iy + 1) % cells, cells), hash01((ix + 1) % cells, (iy + 1) % cells, cells)
        return (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty

    def pixel(x, y):
        v = int(255 * (0.55 * noise(x, y, 8) + 0.3 * noise(x, y, 16) + 0.15 * noise(x, y, 32)))
        return (v, v, v, 255)

    with open(os.path.join(out, "lava_crust.png"), "wb") as f:
        f.write(png_bytes(size, size, pixel))


def make_pools():
    # Project surface shader demos (assets/shaders, assets/scenes/surfaces.scene). View only: no collision
    out = os.path.join(OUT_DIR, "props")
    os.makedirs(out, exist_ok=True)
    for name, color, roughness in (("water", (0.03, 0.2, 0.3), 0.15), ("lava", (0.08, 0.03, 0.02), 0.9)):
        write_style_glb(os.path.join(out, name + "_pool.glb"), name + "_pool", [
            pool_grid() + (None, pbr(name, color, roughness=roughness, surface=name, noCollide=1)),
        ])


def make_water_sheet():
    # The water surface of assets/scenes/water.scene: a 1 x 1 sheet (scale it to the pool), dense enough for the vertex waves.
    # View only; the scene's `water` object is what the simulation reads. Base color = shallow color and opacity
    out = os.path.join(OUT_DIR, "props")
    os.makedirs(out, exist_ok=True)
    material = pbr("water_sheet", (0.08, 0.32, 0.4), roughness=0.12, water=0.05, waterWaveLength=3.0,
                   waterFoamWidth=0.3, waterDepth=1.4)
    material["pbrMetallicRoughness"]["baseColorFactor"][3] = 0.45
    write_style_glb(os.path.join(out, "water_sheet.glb"), "water_sheet", [pool_grid(half=0.5, cells=64) + (None, material)])


def make_probe_ball():
    # Mirror bead for checking reflection probes (assets/scenes/probes.scene): metal 1, roughness 0.08, so the surroundings reflect as is
    out = os.path.join(OUT_DIR, "props")
    os.makedirs(out, exist_ok=True)
    ball = smooth_sphere((0.0, 0.5, 0.0), 0.5)
    write_style_glb(os.path.join(out, "probe_ball.glb"), "probe_ball", [
        ball + (None, pbr("chrome", (0.95, 0.95, 0.95), roughness=0.08, metallic=1.0)),
    ])


def ellipsoid(center, radii, rings=12, segments=16):
    """A smooth ellipsoid with a different radius per axis. glTF front face = counterclockwise."""
    positions, normals, indices = [], [], []
    for r in range(rings + 1):
        theta = math.pi * r / rings
        for s in range(segments + 1):
            phi = 2 * math.pi * s / segments
            n = (math.sin(theta) * math.cos(phi), math.cos(theta), math.sin(theta) * math.sin(phi))
            positions.append(tuple(center[k] + radii[k] * n[k] for k in range(3)))
            normals.append(normalize((n[0] / radii[0], n[1] / radii[1], n[2] / radii[2])))
    for r in range(rings):
        for s in range(segments):
            a = r * (segments + 1) + s
            b = a + segments + 1
            indices += [a, a + 1, b, a + 1, b + 1, b]
    return positions, normals, indices


def quat_axis(axis, degrees):
    a = math.radians(degrees) * 0.5
    n = normalize(axis)
    return (n[0] * math.sin(a), n[1] * math.sin(a), n[2] * math.sin(a), math.cos(a))


def cape(columns=12, rows=14):
    """A cape hanging from the shoulders (z = back in glTF): the back and the lining, and colors whose alpha frees it from the collar down (mealkit_cloth)."""
    positions, normals, indices, colors = [], [], [], []
    for side in (1, -1):
        base = len(positions)
        for r in range(rows + 1):
            t = r / rows
            for c in range(columns + 1):
                s = 2.0 * c / columns - 1.0  # -1 to 1 over the width
                half = 0.19 + 0.17 * t
                positions.append((s * half, 1.42 - 0.95 * t, 0.08 + 0.09 * (1.0 - s * s) + 0.12 * t))
                normals.append(normalize((side * s * 0.5, 0.1 * side, side)))
                colors.append((1.0, 1.0, 1.0, min(1.0, t * 1.3) if r else 0.0))
        for r in range(rows):
            for c in range(columns):
                a = base + r * (columns + 1) + c
                b = a + columns + 1
                quad = [a, b, a + 1, a + 1, b, b + 1]
                indices += quad if side > 0 else quad[::-1]
    return positions, normals, indices, colors


def face_targets(part):
    """The hero's shape keys, per part of a head of radius 0.2 at a height of 1.62: blink closes the lids, mouthOpen drops the lower lip, smile lifts the corners of the mouth."""
    def moved(name, p):
        x, y, z = p
        if part == "lids" and name == "blink":
            return (0.0, -0.062 * max(0.0, min(1.0, (y - 1.6) / 0.09)) if y > 1.6 else 0.0, 0.0)
        if part == "mouth":
            side = abs(x) / 0.075
            if name == "mouthOpen":
                return (-0.25 * x, -0.055 * (1.0 - min(1.0, side) ** 2) if y < 1.5 else 0.008, 0.0)
            if name == "smile":
                return (0.35 * x, 0.045 * side * side - 0.012, 0.02 * side * side)
        return (0.0, 0.0, 0.0)
    return moved


FACE = ("blink", "smile", "mouthOpen")

# sim::RagdollPart and kRagdollLayout (sim/Ragdoll.h): rest centers above the feet, in fractions of the height
HERO_JOINTS = [("Pelvis", (0, 0.55, 0)), ("Chest", (0, 0.70, 0)), ("Head", (0, 0.875, 0)),
               ("UpperArmL", (0.135, 0.70, 0)), ("LowerArmL", (0.135, 0.54, 0)), ("UpperArmR", (-0.135, 0.70, 0)), ("LowerArmR", (-0.135, 0.54, 0)),
               ("ThighL", (0.055, 0.375, 0)), ("ShinL", (0.055, 0.13, 0)), ("ThighR", (-0.055, 0.375, 0)), ("ShinR", (-0.055, 0.13, 0))]


def make_rig(out_dir, lunge, hero=False):
    # Figure for checking skeletal animation (sandbox's Pawn, scenes/anim.scene): 8 joints, clips idle/run/wave.
    # With lunge (coop's chasers): a leap whose hips really travel forward, for root motion in the simulation (assets/tables/motion.table)
    # With hero (hero.glb, coop's players): one joint per body part of an active ragdoll instead (HERO_JOINTS), no clips, a face with shape keys (FACE)
    # and a cape of cloth. Seen only by the view, so it isn't in the content hash
    # Each part is attached to one joint, only the torso blends between hips and spine (checks weight blending). In glTF forward is -z (+z in MealKit)
    out = os.path.join(out_dir, "characters")
    os.makedirs(out, exist_ok=True)
    # Joints: name, parent, position relative to parent
    joints = [("root", -1, (0, 0, 0)), ("hips", 0, (0, 0.7, 0)), ("spine", 1, (0, 0.3, 0)), ("head", 2, (0, 0.5, 0)),
              ("arm.L", 2, (0.3, 0.25, 0)), ("arm.R", 2, (-0.3, 0.25, 0)), ("leg.L", 1, (0.15, 0, 0)), ("leg.R", 1, (-0.15, 0, 0))]
    if hero:
        joints = [("root", -1, (0, 0, 0))] + [(name, 0, tuple(1.8 * v for v in center)) for name, center in HERO_JOINTS]
    world = []
    for name, parent, t in joints:
        world.append(tuple(t[k] + (world[parent][k] if parent >= 0 else 0) for k in range(3)))
    J = {name: i for i, (name, _, _) in enumerate(joints)}
    parts = []  # (positions, normals, indices, joint (or None = torso), material)
    skin_mat = pbr("rig_skin", (0.95, 0.75, 0.6), roughness=0.5)
    cloth = pbr("rig_cloth", (0.92, 0.92, 0.95), roughness=0.7)  # white so the instance color (player color) shows as is
    dark = pbr("rig_dark", (0.15, 0.15, 0.2), roughness=0.6)
    face = {}  # index of a part: its name in face_targets
    cape_part = None
    if hero:
        size = 0.85  # of the head and its face

        def head(center, radii, material, rings=8, segments=12, moves=None):
            if moves:
                face[len(parts)] = moves
            middle = (0.0, 1.62, 0.0)
            at = tuple(middle[k] + (center[k] - middle[k]) * size for k in range(3))
            parts.append(ellipsoid(at, tuple(size * v for v in radii), rings, segments) + ("Head", material))

        white, lip = pbr("hero_eye", (0.95, 0.95, 0.95), roughness=0.2), pbr("hero_lip", (0.45, 0.1, 0.1), roughness=0.4)
        white["emissiveFactor"], lip["emissiveFactor"] = [0.6, 0.6, 0.6], [0.25, 0.02, 0.02]  # the player's color tints everything else
        head((0, 1.62, 0), (0.2, 0.22, 0.2), skin_mat, 14, 20)
        head((0, 1.58, -0.2), (0.03, 0.035, 0.04), skin_mat)
        for sx in (1, -1):
            head((0.075 * sx, 1.655, -0.165), (0.042, 0.05, 0.03), white)
            head((0.072 * sx, 1.655, -0.188), (0.02, 0.026, 0.014), dark)
            head((0.075 * sx, 1.70, -0.16), (0.052, 0.022, 0.05), skin_mat, moves="lids")
        head((0, 1.5, -0.168), (0.075, 0.012, 0.02), lip, 8, 16, "mouth")
        parts.append(ellipsoid((0, 1.24, 0), (0.2, 0.24, 0.13)) + ("Chest", cloth))
        parts.append(ellipsoid((0, 0.98, 0), (0.17, 0.15, 0.12)) + ("Pelvis", dark))
        for side, sx in (("L", 1), ("R", -1)):
            for name, y, radii, material in (("UpperArm", 1.27, (0.065, 0.17, 0.065), cloth), ("LowerArm", 0.98, (0.055, 0.17, 0.055), skin_mat),
                                             ("Thigh", 0.7, (0.095, 0.26, 0.095), dark), ("Shin", 0.27, (0.08, 0.27, 0.085), dark)):
                parts.append(ellipsoid(((0.243 if "Arm" in name else 0.1) * sx, y, 0), radii) + (name + side, material))
        cape_part = len(parts)
        back = cape()
        parts.append(back[:3] + ("Chest", pbr("hero_cape", (0.55, 0.55, 0.6), roughness=0.8, cloth=0.6, clothStiffness=0.5)))
    else:
        parts.append(ellipsoid((0, 1.0, 0), (0.28, 0.36, 0.2)) + (None, cloth))
        parts.append(ellipsoid((0, 1.62, 0), (0.2, 0.22, 0.2)) + ("head", skin_mat))
        parts.append(ellipsoid((0, 1.6, -0.2), (0.05, 0.05, 0.05)) + ("head", dark))  # nose: marks the front
        for side, sx in (("L", 1), ("R", -1)):
            parts.append(ellipsoid((0.4 * sx, 0.95, 0), (0.08, 0.32, 0.08)) + ("arm." + side, skin_mat))
            parts.append(ellipsoid((0.15 * sx, 0.38, 0), (0.1, 0.36, 0.1)) + ("leg." + side, dark))
    blob = bytearray()
    views, accessors, materials, primitives = [], [], [], []

    def add(data, target, count, kind, ctype=5126, extra=None):
        while len(blob) % 4:
            blob.append(0)
        view = {"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)}
        if target:
            view["target"] = target
        views.append(view)
        blob.extend(data)
        acc = {"bufferView": len(views) - 1, "componentType": ctype, "count": count, "type": kind}
        acc.update(extra or {})
        accessors.append(acc)
        return len(accessors) - 1

    tris = 0
    for number, (positions, normals, indices, joint, material) in enumerate(parts):
        js, ws = [], []
        for p in positions:
            if joint:
                js += [J[joint], 0, 0, 0]
                ws += [1.0, 0.0, 0.0, 0.0]
            else:  # torso: below 0.85 is hips, above 1.05 is spine, blended in between
                t = min(1.0, max(0.0, (p[1] - 0.85) / 0.2))
                js += [J["hips"], J["spine"], 0, 0]
                ws += [1.0 - t, t, 0.0, 0.0]
        flat = [c for p in positions for c in p]
        lo = [min(p[k] for p in positions) for k in range(3)]
        hi = [max(p[k] for p in positions) for k in range(3)]
        attrs = {"POSITION": add(struct.pack("<%df" % len(flat), *flat), 34962, len(positions), "VEC3", extra={"min": lo, "max": hi}),
                 "NORMAL": add(struct.pack("<%df" % (3 * len(normals)), *[c for n in normals for c in n]), 34962, len(normals), "VEC3"),
                 "JOINTS_0": add(struct.pack("<%dB" % len(js), *js), 34962, len(positions), "VEC4", ctype=5121),
                 "WEIGHTS_0": add(struct.pack("<%df" % len(ws), *ws), 34962, len(positions), "VEC4")}
        idx = add(struct.pack("<%dH" % len(indices), *indices), 34963, len(indices), "SCALAR", ctype=5123)
        if not any(m is material for m in materials):  # the same material only once (budget: material count)
            materials.append(material)
        if number == cape_part:
            attrs["COLOR_0"] = add(struct.pack("<%df" % (4 * len(positions)), *[c for v in back[3] for c in v]), 34962, len(positions), "VEC4")
        primitives.append({"attributes": attrs, "indices": idx, "material": next(i for i, m in enumerate(materials) if m is material)})
        if hero:  # every primitive of a glTF mesh has the same targets
            moved, targets = face_targets(face.get(number)), []
            for target in FACE:
                original = [(p[0] / 0.85, 1.62 + (p[1] - 1.62) / 0.85, p[2] / 0.85) for p in positions]  # as face_targets knows the head
                deltas = [tuple(0.85 * v for v in moved(target, p)) for p in original]
                lo, hi = [min(d[k] for d in deltas) for k in range(3)], [max(d[k] for d in deltas) for k in range(3)]
                targets.append({"POSITION": add(struct.pack("<%df" % (3 * len(deltas)), *[c for d in deltas for c in d]), 34962, len(deltas), "VEC3",
                                                extra={"min": lo, "max": hi})})
            primitives[-1]["targets"] = targets
        tris += len(indices) // 3
    ibm = []
    for w in world:  # inverse bind = inverse of the bind pose joint world (translation only), column-major
        ibm += [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -w[0], -w[1], -w[2], 1]
    ibm_acc = add(struct.pack("<%df" % len(ibm), *ibm), None, len(world), "MAT4")
    file = "hero" if hero else "rig_figure"
    nodes = [{"name": file, "mesh": 0, "skin": 0}]
    for i, (name, parent, t) in enumerate(joints):
        node = {"name": name, "translation": list(t)}
        children = [1 + k for k, j in enumerate(joints) if j[1] == i]
        if children:
            node["children"] = children
        nodes.append(node)

    # Clips: (joint, path, axis, (key time, value)). 10 Hz keys, linear, last key = first key (looping)
    def wave(period, amp, offset=0.0, absolute=False):
        steps = max(2, int(round(period * 10)))
        times = [period * k / steps for k in range(steps + 1)]
        values = [amp * math.sin(2 * math.pi * t / period) for t in times]
        if absolute:
            values = [abs(v) for v in values]
        return times, [v + offset for v in values]

    clips = {
        "idle": [("spine", "rotation", (0, 0, 1), wave(2.0, 3.0)), ("arm.L", "rotation", (0, 0, 1), wave(2.0, 4.0)),
                 ("arm.R", "rotation", (0, 0, 1), wave(2.0, -4.0)), ("head", "rotation", (0, 1, 0), wave(4.0, 8.0))],
        "run": [("leg.L", "rotation", (1, 0, 0), wave(0.6, 35.0)), ("leg.R", "rotation", (1, 0, 0), wave(0.6, -35.0)),
                ("arm.L", "rotation", (1, 0, 0), wave(0.6, -40.0)), ("arm.R", "rotation", (1, 0, 0), wave(0.6, 40.0)),
                ("spine", "rotation", (1, 0, 0), wave(0.6, 0.0, offset=-8.0)),
                ("hips", "translation", None, wave(0.3, 0.05, absolute=True))],
        "wave": [("arm.R", "rotation", (0, 0, 1), wave(0.8, 20.0, offset=-150.0)), ("head", "rotation", (0, 0, 1), wave(0.8, 5.0))],
    }
    if hero:
        clips = {}
    if lunge:
        # Crouch (0.3 s), leap 3 m (0.4 s), land (0.3 s). Hips translation keys are (up, forward) here, forward is -z in glTF
        times = [0.1 * k for k in range(11)]
        travel = [0.0, 0.0, 0.0, 0.0, 0.7, 1.6, 2.4, 2.9, 3.0, 3.0, 3.0]
        height = [0.0, -0.08, -0.14, -0.16, 0.05, 0.16, 0.08, -0.12, -0.08, -0.03, 0.0]
        lean = [0.0, -12.0, -20.0, -24.0, -40.0, -45.0, -35.0, -20.0, -12.0, -5.0, 0.0]
        arms = [0.0, -20.0, -35.0, -45.0, 80.0, 100.0, 90.0, 60.0, 35.0, 15.0, 0.0]
        legs = [0.0, 10.0, 18.0, 20.0, -30.0, -40.0, -25.0, 10.0, 8.0, 3.0, 0.0]
        clips["lunge"] = [("hips", "translation", None, (times, list(zip(height, travel)))), ("spine", "rotation", (1, 0, 0), (times, lean)),
                          ("arm.L", "rotation", (1, 0, 0), (times, arms)), ("arm.R", "rotation", (1, 0, 0), (times, arms)),
                          ("leg.L", "rotation", (1, 0, 0), (times, legs)), ("leg.R", "rotation", (1, 0, 0), (times, [-v for v in legs]))]
    animations = []
    for clip_name, channels in clips.items():
        samplers, chans = [], []
        for joint, path, axis, (times, values) in channels:
            t_acc = add(struct.pack("<%df" % len(times), *times), None, len(times), "SCALAR", extra={"min": [min(times)], "max": [max(times)]})
            if path == "rotation":
                vals = [c for v in values for c in quat_axis(axis, v)]
                v_acc = add(struct.pack("<%df" % len(vals), *vals), None, len(values), "VEC4")
            else:
                base = joints[J[joint]][2]
                moves = [v if isinstance(v, tuple) else (v, 0.0) for v in values]
                vals = [c for up, forward in moves for c in (base[0], base[1] + up, base[2] - forward)]
                v_acc = add(struct.pack("<%df" % len(vals), *vals), None, len(values), "VEC3")
            samplers.append({"input": t_acc, "output": v_acc, "interpolation": "LINEAR"})
            chans.append({"sampler": len(samplers) - 1, "target": {"node": 1 + J[joint], "path": path}})
        animations.append({"name": clip_name, "samplers": samplers, "channels": chans})
    while len(blob) % 4:
        blob.append(0)
    gltf = {
        "asset": {"version": "2.0", "generator": "MealKit make_sample_models.py"},
        "scene": 0, "scenes": [{"nodes": [0, 1]}], "nodes": nodes,
        "skins": [{"name": "rig", "joints": list(range(1, 1 + len(joints))), "inverseBindMatrices": ibm_acc, "skeleton": 1}],
        "meshes": [dict({"name": file, "primitives": primitives}, **({"weights": [0.0] * len(FACE), "extras": {"targetNames": list(FACE)}} if hero else {}))], "materials": materials, "animations": animations,
        "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accessors,
    }
    if not animations:  # glTF allows no empty list
        del gltf["animations"]
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    js += b" " * ((4 - len(js) % 4) % 4)
    total = 12 + 8 + len(js) + 8 + len(blob)
    path = os.path.join(out, file + ".glb")
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        f.write(struct.pack("<II", len(blob), 0x004E4942))
        f.write(blob)
    print("wrote %s (%d triangles, %d joints, %d clips, %d bytes)" % (os.path.relpath(path, ROOT), tris, len(joints), len(clips), total))


# The starter clips of a new 3D project (templates/shared, tools/project_common.ps1): a plain figure with elbows and knees and one clip for each move.
# The joints have the names of VRM 1.0, so the clips fit another humanoid (a VRM avatar, asset/Retarget.h): name the file in its "animations"
STARTER_JOINTS = [("hips", None, (0.0, 0.95, 0.0)), ("spine", "hips", (0.0, 1.07, 0.0)), ("chest", "spine", (0.0, 1.22, 0.0)),
                  ("neck", "chest", (0.0, 1.45, 0.0)), ("head", "neck", (0.0, 1.52, 0.0))]
for _side, _x in (("left", 1.0), ("right", -1.0)):
    STARTER_JOINTS += [(_side + "UpperArm", "chest", (0.2 * _x, 1.40, 0.0)), (_side + "LowerArm", _side + "UpperArm", (0.2 * _x, 1.12, 0.0)),
                       (_side + "Hand", _side + "LowerArm", (0.2 * _x, 0.86, 0.0)), (_side + "UpperLeg", "hips", (0.1 * _x, 0.92, 0.0)),
                       (_side + "LowerLeg", _side + "UpperLeg", (0.1 * _x, 0.50, 0.0)), (_side + "Foot", _side + "LowerLeg", (0.1 * _x, 0.08, 0.0))]


STARTER_ONCE = ("jump", "land")  # begin and end differently


def starter_clips():
    """name: (seconds, pose(t) -> ({joint: [(axis, degrees), ...] applied in order}, hips (up, forward))). Every clip loops but those of STARTER_ONCE.
    Forward is -z: a positive turn about x swings a hanging limb forward, a negative one leans the spine and nods the head.
    The right side mirrors the left: turns about y and z change sign."""

    def limbs(pose, side, shoulder=(), elbow=0.0, thigh=0.0, knee=0.0):
        mirror = 1.0 if side == "left" else -1.0
        pose[side + "UpperArm"] = [(axis, degrees if axis == "x" else mirror * degrees) for axis, degrees in shoulder]
        pose[side + "LowerArm"] = [("x", elbow)]
        pose[side + "UpperLeg"] = [("x", thigh)]
        pose[side + "LowerLeg"] = [("x", -knee)]
        pose[side + "Foot"] = [("x", knee - thigh)]  # the sole stays level

    def idle(t):
        breathe = math.sin(2 * math.pi * t / 4.0)
        pose = {"chest": [("x", 1.5 * breathe)], "head": [("y", 5.0 * math.sin(2 * math.pi * t / 4.0))]}
        for side in ("left", "right"):
            limbs(pose, side, shoulder=[("z", 5.0 + 1.5 * breathe)], elbow=8.0)
        return pose, (0.0, 0.0)

    def gait(t, period, stride, knee, swing, elbow, lean, bob):
        phase = 2 * math.pi * t / period
        pose = {"spine": [("x", -lean)], "chest": [("y", 5.0 * math.sin(phase))]}
        for side, offset in (("left", 0.0), ("right", math.pi)):
            forward, moving = math.sin(phase + offset), math.cos(phase + offset)
            limbs(pose, side, shoulder=[("z", 6.0), ("x", -swing * forward)], elbow=elbow + 0.3 * swing * max(0.0, -forward),
                  thigh=stride * forward, knee=4.0 + knee * max(0.0, moving))
        return pose, (bob * (abs(math.cos(phase)) - 1.0), 0.0)

    def sit(t):  # on a seat as high as the knee; the thighs level, the shins down, the hands on the lap
        breathe = math.sin(2 * math.pi * t / 4.0)
        pose = {"chest": [("x", 1.5 * breathe)], "head": [("y", 4.0 * breathe)]}
        for side in ("left", "right"):
            limbs(pose, side, shoulder=[("x", 20.0), ("z", 4.0)], elbow=55.0, thigh=90.0, knee=90.0)
        return pose, (-0.42, 0.0)

    def clap(t):  # hands in front of the chest, apart and together once
        closed = 0.5 - 0.5 * math.cos(2 * math.pi * t / 0.5)

        def between(a, b):
            return a + (b - a) * closed

        pose = {"head": [("x", -4.0)]}
        for side in ("left", "right"):
            limbs(pose, side, shoulder=[("x", between(18.0, 27.0)), ("y", between(5.0, 26.0))], elbow=between(96.0, 84.0))
        return pose, (0.0, 0.0)

    def nod(t):  # twice, then a breath
        dip = math.sin(math.pi * t / 0.4) ** 2 if t < 0.8 else 0.0
        pose = {"neck": [("x", -8.0 * dip)], "head": [("x", -18.0 * dip)]}
        for side in ("left", "right"):
            limbs(pose, side, shoulder=[("z", 5.0)], elbow=8.0)
        return pose, (0.0, 0.0)

    def cheer(t):  # both arms up and a hop
        up = math.sin(math.pi * t / 0.8) ** 2
        pose = {"chest": [("x", 4.0)], "head": [("x", 8.0 + 4.0 * up)]}
        for side in ("left", "right"):
            limbs(pose, side, shoulder=[("z", 140.0 + 25.0 * up)], elbow=35.0 - 25.0 * up, thigh=14.0 * (1.0 - up), knee=28.0 * (1.0 - up))
        # crouched by the bent knees between the hops
        return pose, (0.14 * up - 0.025 * (1.0 - up), 0.0)

    # In the air the game moves the body, so the hips stay where they are: only what is bent takes them down
    def bent(t, thigh, arms, elbow, forward, lean):
        pose = {"spine": [("x", -lean)], "head": [("x", 0.5 * lean)]}
        for side in ("left", "right"):
            limbs(pose, side, shoulder=[("z", arms), ("x", forward)], elbow=elbow, thigh=thigh, knee=2.0 * thigh)
        return pose, (-0.84 * (1.0 - math.cos(math.radians(thigh))), 0.0)

    def jump(t):  # off the ground at once: the legs stretch, the arms swing up, then the knees come along
        push, tuck = min(1.0, t / 0.15), max(0.0, min(1.0, (t - 0.15) / 0.35))
        pose, _ = bent(t, 32.0 * (1.0 - push), 12.0 + 45.0 * push, 25.0, -25.0 + 75.0 * push, 10.0 * (1.0 - push))
        for side, thigh, knee in (("left", 48.0, 70.0), ("right", 12.0, 38.0)):
            if tuck > 0.0:
                limbs(pose, side, shoulder=[("z", 57.0), ("x", 50.0 - 35.0 * tuck)], elbow=25.0 + 10.0 * tuck, thigh=thigh * tuck, knee=knee * tuck)
        return pose, (0.0, 0.0)

    def fall(t):  # arms out for balance, the legs hanging a little bent
        sway = math.sin(2 * math.pi * t / 1.0)
        pose = {"spine": [("x", -6.0)], "head": [("x", -8.0)], "chest": [("y", 3.0 * sway)]}
        for side, offset in (("left", 1.0), ("right", -1.0)):
            limbs(pose, side, shoulder=[("z", 62.0 + 6.0 * sway * offset), ("x", 12.0)], elbow=30.0, thigh=22.0 + 7.0 * sway * offset, knee=38.0 + 8.0 * sway * offset)
        return pose, (0.0, 0.0)

    def land(t):  # down into the knees at once, then up again
        down = math.sin(math.pi * min(1.0, (t + 0.06) / 0.46)) if t < 0.4 else 0.0
        return bent(t, 42.0 * down, 5.0 + 30.0 * down, 8.0 + 25.0 * down, 12.0 * down, 18.0 * down)

    return {"idle": (4.0, idle), "walk": (1.0, lambda t: gait(t, 1.0, 25.0, 40.0, 22.0, 15.0, 3.0, 0.03)),
            "run": (0.6, lambda t: gait(t, 0.6, 45.0, 85.0, 45.0, 75.0, 12.0, 0.06)), "sit": (4.0, sit), "clap": (0.5, clap), "nod": (1.6, nod),
            "cheer": (0.8, cheer), "jump": (0.5, jump), "fall": (1.0, fall), "land": (0.4, land)}


def quat_mul(a, b):  # b first, then a
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx, aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz)


def make_starter_clips(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    J = {name: i for i, (name, _, _) in enumerate(STARTER_JOINTS)}
    world = {name: at for name, _, at in STARTER_JOINTS}
    body = pbr("starter_body", (0.72, 0.76, 0.86), roughness=0.7)
    skin = pbr("starter_skin", (0.93, 0.74, 0.6), roughness=0.5)
    dark = pbr("starter_dark", (0.16, 0.17, 0.24), roughness=0.6)
    parts = [("hips", (0.0, 0.98, 0.0), (0.15, 0.1, 0.11), dark), ("spine", (0.0, 1.12, 0.0), (0.14, 0.12, 0.1), body),
             ("chest", (0.0, 1.32, 0.0), (0.18, 0.15, 0.12), body), ("neck", (0.0, 1.48, 0.0), (0.05, 0.06, 0.05), skin),
             ("head", (0.0, 1.65, 0.0), (0.13, 0.15, 0.13), skin), ("head", (0.0, 1.63, -0.13), (0.025, 0.03, 0.03), dark)]  # nose: marks the front
    for side, x in (("left", 1.0), ("right", -1.0)):
        parts += [(side + "UpperArm", (0.2 * x, 1.26, 0.0), (0.055, 0.16, 0.055), body), (side + "LowerArm", (0.2 * x, 0.99, 0.0), (0.045, 0.15, 0.045), skin),
                  (side + "Hand", (0.2 * x, 0.80, 0.0), (0.035, 0.07, 0.045), skin), (side + "UpperLeg", (0.1 * x, 0.71, 0.0), (0.075, 0.23, 0.075), dark),
                  (side + "LowerLeg", (0.1 * x, 0.29, 0.0), (0.06, 0.22, 0.06), dark), (side + "Foot", (0.1 * x, 0.045, -0.04), (0.06, 0.045, 0.12), body)]
    blob = bytearray()
    views, accessors, materials, primitives = [], [], [], []

    def add(values, count, kind, ctype=5126, target=None, extra=None):
        while len(blob) % 4:
            blob.append(0)
        data = struct.pack("<%d%s" % (len(values), {5121: "B", 5123: "H", 5126: "f"}[ctype]), *values)
        view = {"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)}
        if target:
            view["target"] = target
        views.append(view)
        blob.extend(data)
        acc = {"bufferView": len(views) - 1, "componentType": ctype, "count": count, "type": kind}
        acc.update(extra or {})
        accessors.append(acc)
        return len(accessors) - 1

    for joint, center, radii, material in parts:
        positions, normals, indices = ellipsoid(center, radii, 8, 10)
        if material not in materials:
            materials.append(material)
        count = len(positions)
        lo, hi = [min(p[k] for p in positions) for k in range(3)], [max(p[k] for p in positions) for k in range(3)]
        attributes = {"POSITION": add([c for p in positions for c in p], count, "VEC3", target=34962, extra={"min": lo, "max": hi}),
                      "NORMAL": add([c for n in normals for c in n], count, "VEC3", target=34962),
                      "JOINTS_0": add([J[joint], 0, 0, 0] * count, count, "VEC4", ctype=5121, target=34962),
                      "WEIGHTS_0": add([1.0, 0.0, 0.0, 0.0] * count, count, "VEC4", target=34962)}
        primitives.append({"attributes": attributes, "indices": add(indices, len(indices), "SCALAR", ctype=5123, target=34963),
                           "material": materials.index(material)})
    ibm = []
    for name, _, _ in STARTER_JOINTS:
        w = world[name]
        ibm += [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -w[0], -w[1], -w[2], 1]
    ibm_acc = add(ibm, len(STARTER_JOINTS), "MAT4")
    nodes = [{"name": "starter_clips", "mesh": 0, "skin": 0}]
    for name, parent, at in STARTER_JOINTS:
        node = {"name": name, "translation": [at[k] - (world[parent][k] if parent else 0.0) for k in range(3)]}
        children = [1 + k for k, (_, p, _) in enumerate(STARTER_JOINTS) if p == name]
        if children:
            node["children"] = children
        nodes.append(node)
    animations = []
    for clip, (seconds, pose) in starter_clips().items():
        keys = max(2, int(round(seconds * 20)))  # 20 Hz, the last key = the first when it loops
        times = [seconds * k / keys for k in range(keys + 1)]
        poses = [pose(0.0 if k == keys and clip not in STARTER_ONCE else t) for k, t in enumerate(times)]
        time_acc = add(times, len(times), "SCALAR", extra={"min": [0.0], "max": [times[-1]]})
        samplers, channels = [], []

        def channel(joint, path, values, kind):
            samplers.append({"input": time_acc, "output": add(values, len(times), kind), "interpolation": "LINEAR"})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": 1 + J[joint], "path": path}})

        for name, _, _ in STARTER_JOINTS:  # every joint in every clip: a clip says the whole pose
            values = []
            for turns, _ in poses:
                q = (0.0, 0.0, 0.0, 1.0)
                for axis, degrees in turns.get(name, []):
                    q = quat_mul(quat_axis({"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}[axis], degrees), q)
                values += q
            channel(name, "rotation", values, "VEC4")
        base = world["hips"]
        channel("hips", "translation", [c for _, (up, forward) in poses for c in (base[0], base[1] + up, base[2] - forward)], "VEC3")
        animations.append({"name": clip, "samplers": samplers, "channels": channels})
    while len(blob) % 4:
        blob.append(0)
    gltf = {"asset": {"version": "2.0", "generator": "MealKit make_sample_models.py"}, "scene": 0, "scenes": [{"nodes": [0, 1]}], "nodes": nodes,
            "skins": [{"name": "starter", "joints": list(range(1, 1 + len(STARTER_JOINTS))), "inverseBindMatrices": ibm_acc, "skeleton": 1}],
            "meshes": [{"name": "starter_clips", "primitives": primitives}], "materials": materials, "animations": animations,
            "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accessors}
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    js += b" " * ((4 - len(js) % 4) % 4)
    path = os.path.join(out_dir, "starter_clips.glb")
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        f.write(struct.pack("<II", len(blob), 0x004E4942))
        f.write(blob)
    print("wrote %s (%d joints, %d clips)" % (os.path.relpath(path, ROOT), len(STARTER_JOINTS), len(animations)))


def make_intro_cutscene():
    """Camera animation like one exported from Blender: a camera node with translation/rotation keys (models/cutscenes/intro.glb)."""
    out = os.path.join(OUT_DIR, "cutscenes")
    os.makedirs(out, exist_ok=True)

    def look_quat(eye, target):  # glTF space: the camera looks along -z, y up
        z = normalize(sub(eye, target))
        x = normalize(cross((0.0, 1.0, 0.0), z))
        y = cross(z, x)
        m00, m11, m22 = x[0], y[1], z[2]
        tr = m00 + m11 + m22
        if tr > 0:
            s4 = math.sqrt(tr + 1.0) * 2.0
            return ((y[2] - z[1]) / s4, (z[0] - x[2]) / s4, (x[1] - y[0]) / s4, 0.25 * s4)
        if m00 > m11 and m00 > m22:
            s4 = math.sqrt(1.0 + m00 - m11 - m22) * 2.0
            return (0.25 * s4, (y[0] + x[1]) / s4, (z[0] + x[2]) / s4, (y[2] - z[1]) / s4)
        if m11 > m22:
            s4 = math.sqrt(1.0 + m11 - m00 - m22) * 2.0
            return ((y[0] + x[1]) / s4, 0.25 * s4, (z[1] + y[2]) / s4, (z[0] - x[2]) / s4)
        s4 = math.sqrt(1.0 + m22 - m00 - m11) * 2.0
        return ((z[0] + x[2]) / s4, (z[1] + y[2]) / s4, 0.25 * s4, (x[1] - y[0]) / s4)

    seconds, keys = 3.0, 13
    times, positions, rotations = [], [], []
    for i in range(keys):
        t = i / (keys - 1)
        u = t * t * (3.0 - 2.0 * t)
        angle = math.radians(-60.0 + 150.0 * u)  # sweeps around the arena
        radius = 34.0 - 14.0 * u
        eye = (math.sin(angle) * radius, 20.0 - 10.0 * u, math.cos(angle) * radius)
        times.append(seconds * t)
        positions += eye
        rotations += look_quat(eye, (0.0, 1.0 - 0.2 * u, 0.0))
    blob = bytearray()
    views, accessors = [], []

    def add(values, count, kind, extra=None):
        while len(blob) % 4:
            blob.append(0)
        data = struct.pack("<%df" % len(values), *values)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)})
        blob.extend(data)
        acc = {"bufferView": len(views) - 1, "componentType": 5126, "count": count, "type": kind}
        acc.update(extra or {})
        accessors.append(acc)
        return len(accessors) - 1

    t_acc = add(times, keys, "SCALAR", {"min": [0.0], "max": [seconds]})
    p_acc = add(positions, keys, "VEC3")
    r_acc = add(rotations, keys, "VEC4")
    gltf = {
        "asset": {"version": "2.0", "generator": "MealKit make_sample_models.py"},
        "scene": 0, "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "Camera", "camera": 0, "translation": positions[0:3], "rotation": rotations[0:4]}],
        "cameras": [{"type": "perspective", "perspective": {"yfov": math.radians(50.0), "znear": 0.1, "aspectRatio": 1.7778}}],
        "animations": [{"name": "intro", "samplers": [{"input": t_acc, "output": p_acc, "interpolation": "LINEAR"},
                                                     {"input": t_acc, "output": r_acc, "interpolation": "LINEAR"}],
                        "channels": [{"sampler": 0, "target": {"node": 0, "path": "translation"}},
                                     {"sampler": 1, "target": {"node": 0, "path": "rotation"}}]}],
        "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accessors,
    }
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    js += b" " * ((4 - len(js) % 4) % 4)
    total = 12 + 8 + len(js) + 8 + len(blob)
    path = os.path.join(out, "intro.glb")
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        f.write(struct.pack("<II", len(blob), 0x004E4942))
        f.write(blob)
    print("wrote %s (%d keys, %d bytes)" % (os.path.relpath(path, ROOT), keys, total))


def add_block(part, corners):
    """A six-sided block from 8 corners: 4 of the bottom, then the 4 above them, both in the same direction around."""
    inside = tuple(sum(c[k] for c in corners) / 8 for k in range(3))
    faces = [(0, 1, 2, 3), (4, 5, 6, 7)] + [(i, (i + 1) % 4, (i + 1) % 4 + 4, i + 4) for i in range(4)]
    for a, b, c, d in faces:
        part.flat_triangle(corners[a], corners[b], corners[c], inside)
        part.flat_triangle(corners[a], corners[c], corners[d], inside)


def add_box(part, lo, hi):
    add_block(part, [(x, y, z) for y in (lo[1], hi[1]) for x, z in ((lo[0], lo[2]), (hi[0], lo[2]), (hi[0], hi[2]), (lo[0], hi[2]))])


def make_buggy():
    # The arena's open car: a body around the middle of its physics box, nose toward +z, and one wheel around its axle (the x axis).
    # The game's color tints it, so the paint is almost white. Sizes match the sample's sim/Tuning.h defaultBuggy
    out = os.path.join(OUT_DIR, "props")
    os.makedirs(out, exist_ok=True)
    paint, dark, metal, light = Part((0.95, 0.95, 0.95)), Part((0.06, 0.06, 0.07)), Part((0.45, 0.45, 0.48)), Part((1.0, 0.95, 0.7))
    add_box(paint, (-0.6, -0.3, -1.45), (0.6, -0.12, 1.45))  # floor
    add_block(paint, [(-0.55, -0.12, 0.62), (0.55, -0.12, 0.62), (0.45, -0.12, 1.5), (-0.45, -0.12, 1.5),
                      (-0.5, 0.36, 0.62), (0.5, 0.36, 0.62), (0.38, 0.12, 1.45), (-0.38, 0.12, 1.45)])  # hood, lower at the nose
    add_block(paint, [(-0.55, -0.12, -1.45), (0.55, -0.12, -1.45), (0.55, -0.12, -0.5), (-0.55, -0.12, -0.5),
                      (-0.45, 0.22, -1.4), (0.45, 0.22, -1.4), (0.5, 0.36, -0.55), (-0.5, 0.36, -0.55)])  # tail
    for x in (-0.6, 0.48):  # the sides of the cabin
        add_box(paint, (x, -0.12, -0.5), (x + 0.12, 0.2, 0.62))
    add_box(dark, (-0.4, 0.3, -0.62), (0.4, 0.75, -0.48))  # seat back
    add_box(dark, (-0.62, -0.28, 1.42), (0.62, -0.08, 1.6))  # bumpers
    add_box(dark, (-0.62, -0.28, -1.6), (0.62, -0.08, -1.42))
    for x in (-0.5, 0.42):  # roll bar
        add_box(metal, (x, 0.2, -0.72), (x + 0.08, 1.25, -0.64))
    add_box(metal, (-0.5, 1.25, -0.72), (0.5, 1.33, -0.64))
    for x in (-0.36, 0.18):  # headlights
        add_box(light, (x, -0.04, 1.44), (x + 0.18, 0.1, 1.52))
    for part in (paint, dark, metal, light):  # written with the nose toward +z as in the engine, glTF has z the other way
        part.positions = [(x, y, -z) for x, y, z in part.positions]
        part.normals = [(x, y, -z) for x, y, z in part.normals]
        part.indices.reverse()
    write_glb(os.path.join(out, "buggy.glb"), "buggy", [paint, dark, metal, light])

    tire, hub = Part((0.07, 0.07, 0.08)), Part((0.75, 0.75, 0.78))
    for part, radius, half, sides in ((tire, 0.4, 0.14, 16), (hub, 0.2, 0.155, 6)):
        rim = [(radius * math.cos(2 * math.pi * i / sides), radius * math.sin(2 * math.pi * i / sides)) for i in range(sides)]
        for i in range(sides):
            (y0, z0), (y1, z1) = rim[i], rim[(i + 1) % sides]
            part.flat_triangle((-half, y0, z0), (half, y0, z0), (half, y1, z1), (0, 0, 0))
            part.flat_triangle((-half, y0, z0), (half, y1, z1), (-half, y1, z1), (0, 0, 0))
            for x in (-half, half):
                part.flat_triangle((x, 0, 0), (x, y0, z0), (x, y1, z1), (0, 0, 0))
    write_glb(os.path.join(out, "buggy_wheel.glb"), "buggy_wheel", [tire, hub])


def write_engine_facing(path, name, parts):
    """Written with the nose toward +z as in the engine, glTF has z the other way."""
    for part in parts:
        part.positions = [(x, y, -z) for x, y, z in part.positions]
        part.normals = [(x, y, -z) for x, y, z in part.normals]
        part.indices.reverse()
    write_glb(path, name, parts)


def add_wheel(tire, hub, radius, half):
    """A wheel around its axle, the x axis."""
    for part, r, h, sides in ((tire, radius, half, 18), (hub, radius * 0.6, half + 0.012, 6)):
        rim = [(r * math.cos(2 * math.pi * i / sides), r * math.sin(2 * math.pi * i / sides)) for i in range(sides)]
        for i in range(sides):
            (y0, z0), (y1, z1) = rim[i], rim[(i + 1) % sides]
            part.flat_triangle((-h, y0, z0), (h, y0, z0), (h, y1, z1), (0, 0, 0))
            part.flat_triangle((-h, y0, z0), (h, y1, z1), (-h, y1, z1), (0, 0, 0))
            for x in (-h, h):
                part.flat_triangle((x, 0, 0), (x, y0, z0), (x, y1, z1), (0, 0, 0))


def make_racing():
    # The racing sample's sports car and motorbike with its rider, around the middle of their physics boxes. Sizes match assets/tables/vehicles.table.
    # The game's color tints them, so the paint is almost white
    out = os.path.join(ROOT, "samples", "racing", "assets", "models", "props")
    os.makedirs(out, exist_ok=True)
    paint, dark, glass, light, red = Part((0.95, 0.95, 0.95)), Part((0.05, 0.05, 0.06)), Part((0.1, 0.14, 0.18)), Part((1.0, 0.95, 0.75)), Part((0.8, 0.05, 0.03))

    def slab(part, half0, half1, z0, z1, y0, y1, inset0=0.0, inset1=0.0):  # a block whose top is narrower (half1) and pulled in at the back and front
        add_block(part, [(-half0, y0, z0), (half0, y0, z0), (half0, y0, z1), (-half0, y0, z1),
                         (-half1, y1, z0 + inset0), (half1, y1, z0 + inset0), (half1, y1, z1 - inset1), (-half1, y1, z1 - inset1)])

    slab(paint, 0.84, 0.86, -0.82, 0.82, -0.26, 0.12)          # between the axles
    slab(paint, 0.62, 0.8, 0.82, 2.0, -0.2, 0.14, 0.0, 0.25)   # nose
    slab(paint, 0.62, 0.8, -2.0, -0.82, -0.2, 0.2, 0.12, 0.0)  # tail
    for z in (1.25, -1.25):  # fenders over the wheels
        add_box(paint, (-0.9, 0.1, z - 0.42), (0.9, 0.2, z + 0.42))
    slab(glass, 0.72, 0.52, -1.0, 0.7, 0.12, 0.5, 0.45, 0.75)  # windows
    slab(paint, 0.53, 0.5, -0.58, 0.0, 0.5, 0.55)              # roof
    add_box(dark, (-0.7, -0.27, 1.85), (0.7, -0.2, 2.1))       # splitter
    for x in (-0.6, 0.54):  # wing
        add_box(dark, (x, 0.18, -1.9), (x + 0.06, 0.46, -1.78))
    slab(dark, 0.8, 0.8, -2.05, -1.7, 0.46, 0.5)
    for x in (-0.62, 0.36):
        add_box(light, (x, -0.02, 1.86), (x + 0.26, 0.07, 1.96))
        add_box(red, (x, 0.02, -2.02), (x + 0.26, 0.1, -1.94))
    write_engine_facing(os.path.join(out, "coupe.glb"), "coupe", [paint, dark, glass, light, red])
    tire, hub = Part((0.06, 0.06, 0.07)), Part((0.7, 0.7, 0.74))
    add_wheel(tire, hub, 0.36, 0.13)
    write_glb(os.path.join(out, "coupe_wheel.glb"), "coupe_wheel", [tire, hub])

    paint, dark, metal, light = Part((0.95, 0.95, 0.95)), Part((0.07, 0.07, 0.08)), Part((0.5, 0.5, 0.54)), Part((1.0, 0.95, 0.75))
    slab(metal, 0.13, 0.15, -0.35, 0.35, -0.22, 0.06)                 # engine
    slab(paint, 0.12, 0.16, -0.05, 0.45, 0.06, 0.3, 0.05, 0.1)        # tank
    slab(dark, 0.14, 0.12, -0.75, 0.0, 0.14, 0.24, 0.0, 0.05)         # seat
    slab(paint, 0.12, 0.08, -0.95, -0.55, 0.2, 0.32, 0.1, 0.1)        # tail
    slab(paint, 0.17, 0.12, 0.4, 0.8, 0.02, 0.42, 0.05, 0.2)          # fairing
    add_box(light, (-0.08, 0.16, 0.74), (0.08, 0.26, 0.82))
    add_box(dark, (-0.34, 0.4, 0.42), (0.34, 0.45, 0.48))             # handlebar
    for x in (-0.09, 0.05):  # fork and swing arm
        add_block(metal, [(x, -0.25, 0.68), (x + 0.04, -0.25, 0.68), (x + 0.04, -0.25, 0.75), (x, -0.25, 0.75),
                          (x, 0.35, 0.48), (x + 0.04, 0.35, 0.48), (x + 0.04, 0.35, 0.55), (x, 0.35, 0.55)])
        add_box(metal, (x, -0.24, -0.75), (x + 0.04, -0.17, -0.3))
    # the rider, bent over the tank
    slab(paint, 0.2, 0.17, -0.5, -0.15, 0.24, 0.45)                   # hips
    add_block(paint, [(-0.2, 0.42, -0.5), (0.2, 0.42, -0.5), (0.2, 0.36, -0.2), (-0.2, 0.36, -0.2),
                      (-0.23, 0.9, -0.1), (0.23, 0.9, -0.1), (0.21, 0.76, 0.14), (-0.21, 0.76, 0.14)])  # back
    slab(dark, 0.11, 0.09, -0.02, 0.26, 0.86, 1.12, 0.03, 0.05)       # helmet
    for s in (-1, 1):
        x0, x1 = sorted((s * 0.18, s * 0.28))
        add_block(paint, [(x0, 0.24, -0.4), (x1, 0.24, -0.4), (x1, 0.24, -0.22), (x0, 0.24, -0.22),
                          (x0, 0.34, 0.14), (x1, 0.34, 0.14), (x1, 0.2, 0.2), (x0, 0.2, 0.2)])           # thigh
        add_block(dark, [(x0, -0.16, -0.3), (x1, -0.16, -0.3), (x1, -0.16, -0.16), (x0, -0.16, -0.16),
                         (x0, 0.26, 0.06), (x1, 0.26, 0.06), (x1, 0.22, 0.2), (x0, 0.22, 0.2)])          # shin
        add_block(paint, [(x0, 0.42, 0.36), (x1, 0.42, 0.36), (x1, 0.42, 0.46), (x0, 0.42, 0.46),
                          (x0, 0.8, 0.0), (x1, 0.8, 0.0), (x1, 0.8, 0.12), (x0, 0.8, 0.12)])            # arm
    write_engine_facing(os.path.join(out, "motorbike.glb"), "motorbike", [paint, dark, metal, light])
    tire, hub = Part((0.06, 0.06, 0.07)), Part((0.55, 0.55, 0.6))
    add_wheel(tire, hub, 0.34, 0.06)
    write_glb(os.path.join(out, "motorbike_wheel.glb"), "motorbike_wheel", [tire, hub])


def split_block(corners, a, b):
    """Two blocks from one (corners as in add_block), cut across its longest direction at a and b (0..1) on the two sides, so the cut is slanted."""
    def mix(p, q, t):
        return tuple(p[k] + (q[k] - p[k]) * t for k in range(3))
    # Edges 0-1, 3-2, 4-5, 7-6 run along x of the block
    cut = [mix(corners[0], corners[1], a), mix(corners[3], corners[2], b), mix(corners[4], corners[5], a), mix(corners[7], corners[6], b)]
    left = [corners[0], cut[0], cut[1], corners[3], corners[4], cut[2], cut[3], corners[7]]
    right = [cut[0], corners[1], corners[2], cut[1], cut[2], corners[5], corners[6], cut[3]]
    return left, right


def write_pieces_glb(path, name, pieces):
    """A model that breaks: one node per piece with the extra "mealkit_piece" (what the Blender add-on's Cut into Pieces writes).
    pieces: list of (color index, 8 corners). The whole model is all of them together."""
    colors, blocks = pieces
    parts = []
    for color, corners in blocks:
        part = Part(colors[color])
        add_block(part, corners)
        parts.append(part)
    write_glb(path, name, parts)
    with open(path, "rb") as f:
        data = f.read()
    length = struct.unpack_from("<I", data, 12)[0]
    gltf, rest = json.loads(data[20:20 + length]), data[20 + length:]
    primitives = gltf["meshes"][0]["primitives"]
    gltf["materials"] = [gltf["materials"][next(i for i, b in enumerate(blocks) if b[0] == c)] for c in range(len(colors))]
    for (color, _), primitive in zip(blocks, primitives):
        primitive["material"] = color
    gltf["meshes"] = [{"name": "%s_%d" % (name, i), "primitives": [p]} for i, p in enumerate(primitives)]
    gltf["nodes"] = [{"mesh": i, "name": "%s_%d" % (name, i), "extras": {"mealkit_piece": 1}} for i in range(len(primitives))]
    gltf["scenes"] = [{"nodes": list(range(len(primitives)))}]
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    js += b" " * ((4 - len(js) % 4) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 20 + len(js) + len(rest)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        f.write(rest)


def make_breakables():
    # Models that break into pieces: a wooden crate of boards (1 m) and a brick wall (2.4 x 1.6 m), both around their middle
    out = os.path.join(OUT_DIR, "props")
    os.makedirs(out, exist_ok=True)

    def box(lo, hi):
        return [(x, y, z) for y in (lo[1], hi[1]) for x, z in ((lo[0], lo[2]), (hi[0], lo[2]), (hi[0], hi[2]), (lo[0], hi[2]))]

    # Crate: three boards on each side, each broken in two at a slanted cut
    blocks = []
    gap, thick = 0.006, 0.07
    for side in range(6):
        for board in range(3):
            v0, v1 = -0.5 + board / 3 + gap, -0.5 + (board + 1) / 3 - gap
            reach = 0.5 if side < 2 else 0.5 - thick  # the front and back cover the others' edges
            if side >= 2:
                v0, v1 = v0 * reach / 0.5, v1 * reach / 0.5
            along = 0.5 if side < 4 else 0.5 - thick
            a = 0.3 + 0.4 * hash01(side, board, 3)
            b = a + 0.25 * (hash01(side, board, 4) - 0.5)
            corners = box((-along, v0, 0.5 - thick), (along, v1, 0.5))
            for half in split_block([(x, y, z) for x, y, z in corners], a, b):
                if side == 0:
                    moved = half
                elif side == 1:
                    moved = [(x, y, -z) for x, y, z in half]
                elif side < 4:
                    s = 1 if side == 2 else -1
                    moved = [(x, s * z, y) for x, y, z in half]
                else:
                    s = 1 if side == 4 else -1
                    moved = [(s * z, x, y) for x, y, z in half]
                blocks.append(((side + board) % 3, moved))
    write_pieces_glb(os.path.join(out, "break_crate.glb"), "break_crate",
                     (((0.42, 0.25, 0.11), (0.5, 0.31, 0.15), (0.36, 0.2, 0.09)), blocks))

    # Wall: eight rows of bricks, every second row starts with half a brick
    blocks = []
    for row in range(8):
        edges = [-1.2 + 0.4 * i for i in range(7)] if row % 2 == 0 else [-1.2] + [-1.0 + 0.4 * i for i in range(6)] + [1.2]
        y0 = -0.8 + 0.2 * row
        for i in range(len(edges) - 1):
            blocks.append((int(3 * hash01(row, i, 5)), box((edges[i] + 0.006, y0, -0.15), (edges[i + 1] - 0.006, y0 + 0.194, 0.15))))
    write_pieces_glb(os.path.join(out, "break_wall.glb"), "break_wall",
                     (((0.5, 0.17, 0.1), (0.56, 0.22, 0.13), (0.44, 0.14, 0.09)), blocks))


if __name__ == "__main__":
    os.makedirs(OUT_DIR, exist_ok=True)
    make_tree()
    make_rock()
    make_ring()
    make_crate()
    make_fence()
    make_styles()
    make_probe_ball()
    make_pools()
    make_water_sheet()
    make_lava_crust()
    make_rig(OUT_DIR, lunge=False)
    make_rig(os.path.join(ROOT, "templates", "rules", "assets", "models"), lunge=False)  # the players of the template Rules in Luau
    make_rig(os.path.join(ROOT, "samples", "coop", "assets", "models"), lunge=True)
    make_rig(os.path.join(ROOT, "samples", "coop", "assets", "models"), lunge=False, hero=True)
    make_starter_clips(os.path.join(ROOT, "templates", "shared", "assets", "models", "animations"))
    make_intro_cutscene()
    make_buggy()
    make_racing()
    make_breakables()

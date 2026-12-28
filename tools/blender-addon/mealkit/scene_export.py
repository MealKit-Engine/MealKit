# Whole-scene export (docs/ENGINE_PROPOSALS P4): collections named by rule are written to assets/scenes/<name>.scene.
#   col_*      collision boxes (hidden in game)        -> kind solid, box = bounding box of the object
#   obj_*      game object slots                        -> kind from the object's mealkit_kind property, the object name
#                                                          or the collection name (obj_<Kind>), in that order; custom properties = fields
#   art_*      visible meshes / instances               -> kind decoration, model = property mealkit_model
#                                                          (or the instanced collection's name: models/<name>.glb)
#   scatter_*  scatter layers                           -> kind scatter, box = bounding box, custom properties = fields
# Re-export only replaces the entities a previous Blender export wrote (listed in the sidecar art/<scene>.export.json); entities added in MkRender and the environment lines of an existing scene are kept.
#   terrain_*  a mesh -> kind terrain + 16-bit heightmap PNG (assets/terrain/<scene>_<object>.png, rays cast down onto the mesh;
#              property mealkit_resolution = samples per side, default 129)
#   scatter_*  a mesh whose (evaluated) vertices are the instances, optional float attributes yaw and scale per vertex
#              -> kind scatter + assets/terrain/<scene>_<object>.scatter
#   obj_*      also Blender point lights -> point_light (color, energy/200 = intensity, custom distance = range),
#              spot lights -> point_light with a cone (half the spot size, blend = softness, Shadow = castShadow, radius = soft
#              shadow edges, custom property cookie = a PNG relative to assets)
#              and cameras -> virtual_camera (body Fixed, vertical fov)
#   A Blender parent that is exported too becomes the entity's parent (local transform, same combine as the engine).
# Pure Python parts (no bpy) are at the top so the format code can be unit tested.
import json
import os
import re

PREFIXES = ("col_", "obj_", "art_", "scatter_", "terrain_")
SIDECAR = ".export.json"


# ---------- kinds.txt (MealKit-Contract object-kinds format) ----------

def parse_kinds(text):
    """{kind: {"flags": set, "fields": {name: {"type", "default", "enum"}}}}"""
    kinds, kind, field = {}, None, None
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or line.startswith("@"):
            continue
        key, _, rest = line.partition(" ")
        rest = rest.strip()
        if key == "kind":
            kind = {"flags": set(), "fields": {}}
            kinds[rest] = kind
            field = None
        elif kind is None:
            continue
        elif key == "field":
            field = {"type": "string", "default": None, "enum": []}
            kind["fields"][rest] = field
        elif key == "flags":
            if field is None:
                kind["flags"].update(rest.split())
        elif key == "type" and field is not None:
            field["type"] = rest
        elif key == "default" and field is not None:
            field["default"] = rest
        elif key == "enum" and field is not None:
            field["enum"] = rest.split()
    return kinds


def format_field(spec, value):
    """Blender custom property value -> scene field text, by the field type in kinds.txt. Raises ValueError if it doesn't fit."""
    t = spec["type"] if spec else "string"
    if t == "bool":
        if isinstance(value, str):
            if value.lower() in ("true", "false"):
                return value.lower()
            raise ValueError("not a bool")
        return "true" if value else "false"
    if t == "int":
        return str(int(value))
    if t == "float":
        return num(float(value))
    if t == "color":
        if isinstance(value, str):
            if re.fullmatch(r"#[0-9A-Fa-f]{6}", value):
                return value.upper()
            raise ValueError("color must be #RRGGBB")
        r, g, b = (max(0, min(255, int(round(float(c) * 255)))) for c in list(value)[:3])
        return f"#{r:02X}{g:02X}{b:02X}"
    if t == "enum":
        text = str(value)
        if spec["enum"] and text not in spec["enum"]:
            raise ValueError("one of " + " ".join(spec["enum"]))
        return text
    return str(value)


def num(v):
    s = f"{v:.6f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def entity_text(e):
    out = ["entity", f"id {e['id']}", f"name {e['name']}", f"kind {e['kind']}"]
    if e.get("parent_id"):
        out.append(f"parent {e['parent_id']}")
    out += ["position " + " ".join(num(v) for v in e["position"]),
           "rotation " + " ".join(num(v) for v in e["rotation"]),
           "scale " + " ".join(num(v) for v in e["scale"]),
            f"color {e['color']}", f"flags {e['flags']}"]
    if e.get("model"):
        out.append(f"model {e['model']}")
    for name, value in e["fields"]:
        out.append(f"field {name} {value}")
    out.append("end")
    return "\n".join(out) + "\n"


DEFAULT_HEADER = """# MealKit scene
@format scene 4

sun 0.5 0.6 -0.45
sunColor 0.32 0.4 0.66
sky 0.05 0.08 0.18
groundColor 0.04 0.04 0.05
fog 0.06 0.08 0.15 0.018
"""


def split_scene(text):
    """(header text, [entity blocks as (id, name, text)]). Blocks start at a line 'entity' and end at 'end'."""
    header, blocks, current = [], [], None
    for line in text.splitlines():
        if current is None:
            if line.strip() == "entity":
                current = [line]
            else:
                header.append(line)
        else:
            current.append(line)
            if line.strip() == "end":
                eid, name = 0, ""
                for l in current:
                    if l.startswith("id "):
                        eid = int(l[3:])
                    elif l.startswith("name "):
                        name = l[5:]
                blocks.append((eid, name, "\n".join(current) + "\n"))
                current = None
    return "\n".join(header).rstrip("\n") + "\n", blocks


def merge_scene(old_text, previous_owned, entities):
    """Scene text: old header, old entities not written by the last Blender export, then the new entities.
    previous_owned: {name: id} from the sidecar. Reused ids keep references stable; new ids start above the highest one."""
    header, blocks = split_scene(old_text) if old_text else (DEFAULT_HEADER, [])
    kept = [b for b in blocks if not (b[1] in previous_owned and b[0] == previous_owned[b[1]])]
    used = {b[0] for b in kept}
    next_id = max(used | set(previous_owned.values()) | {0}) + 1
    owned = {}
    for e in entities:
        want = previous_owned.get(e["name"])
        if want is None or want in used:
            want = next_id
            next_id += 1
        e["id"] = want
        used.add(want)
        owned[e["name"]] = want
    for e in entities:
        e["parent_id"] = owned.get(e.get("parent_name", ""), 0)
    text = header.rstrip("\n") + "\n\n" + "".join(b[2] + "\n" for b in kept) + "".join(entity_text(e) + "\n" for e in entities)
    return text, owned



# ---------- files that go next to the scene ----------

def png16_gray(samples, size):
    """16-bit grayscale PNG bytes from a list of size*size ints (0..65535), row by row (no PIL in Blender's Python)."""
    import struct
    import zlib

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    raw = bytearray()
    for r in range(size):
        raw.append(0)
        raw += struct.pack(f">{size}H", *samples[r * size:(r + 1) * size])
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 16, 0, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b""))


def scatter_text(points):
    """points: [(x, y, z, yaw, scale)] in engine space -> .scatter text (format 1, same columns the brush writes)."""
    lines = ["# MealKit scatter layer: i x y z yaw scale (written by the Blender export)", "@format scatter 1"]
    lines += ["i " + " ".join(f"{v:.3f}" for v in p) for p in points]
    return "\n".join(lines) + "\n"


def safe_name(name):
    return re.sub(r"[^A-Za-z0-9_-]+", "_", name).strip("_") or "layer"


# ---------- Blender side ----------

def to_engine_vec(v):
    """Blender Z-up right-handed -> engine Y-up left-handed. A model goes Blender -> glTF (x, z, -y) -> the engine's importer
    flips z again (ModelImport.cpp), so a model vertex ends at (x, z, y); scene positions must use the same mapping."""
    return (v[0], v[2], v[1])


def _swap_matrix():
    from mathutils import Matrix
    return Matrix(((1, 0, 0), (0, 0, 1), (0, 1, 0)))


def to_engine_quat(q):
    """Blender quaternion -> engine (x, y, z, w): the rotation matrix seen through the same axis swap (swap @ R @ swap)."""
    c = _swap_matrix()
    r = (c @ q.to_matrix() @ c).to_quaternion()
    return (r.x, r.y, r.z, r.w)


def engine_look_quat(world_quat):
    """Rotation for an engine camera (looks along local +Z, up +Y) that views what a Blender camera (looks along -Z) views."""
    from mathutils import Matrix, Vector
    c = _swap_matrix()
    rot = world_quat.to_matrix()
    forward = (c @ (rot @ Vector((0, 0, -1)))).normalized()
    up = (c @ (rot @ Vector((0, 1, 0)))).normalized()
    x = up.cross(forward).normalized()
    y = forward.cross(x)
    m = Matrix(((x.x, y.x, forward.x), (x.y, y.y, forward.y), (x.z, y.z, forward.z)))
    r = m.to_quaternion()
    return (r.x, r.y, r.z, r.w)


def kind_of_name(name, kinds):
    base = re.sub(r"\.\d+$", "", name)
    if base in kinds:
        return base
    for k in kinds:
        if base.startswith(k + "_") or base.startswith(k + " "):
            return k
    return ""


def collect(scene, kinds, scene_name="scene", watts_per_intensity=200.0):
    """-> (entities, files, problems). files = [(path relative to assets/, bytes)]. Walks collections whose names start
    with a rule prefix (nested collections included). Each entity carries parent_name (a Blender parent that is exported too)."""
    import math

    import mathutils
    from mathutils import Matrix, Quaternion, Vector

    problems, entities, files, seen = [], [], [], set()
    depsgraph = bpy_context_depsgraph(scene)

    def rule_of(coll):
        return next((p for p in PREFIXES if coll.name.startswith(p)), "")

    def engine_matrix(position, rotation, scale):
        return Matrix.LocRotScale(Vector(position), Quaternion((rotation[3], rotation[0], rotation[1], rotation[2])), Vector(scale))

    jobs = []
    for coll in scene.collection.children_recursive:
        rule = rule_of(coll)
        if not rule:
            continue
        hint = re.sub(r"\.\d+$", "", coll.name[len("obj_"):]) if rule == "obj_" else ""
        jobs += [(rule, hint, o) for o in coll.objects]

    for rule, hint, o in jobs:
        if o.name in seen:
            continue
        seen.add(o.name)
        mw = o.matrix_world
        pos, quat, scl = mw.decompose()
        flags = int(o.get("mealkit_flags", 0))
        model = ""
        extra = []  # (field, text) computed from Blender data, overridden by custom properties
        box_like = False
        rotation = to_engine_quat(quat)
        fields_from_props = True

        if o.type == "LIGHT":
            if rule != "obj_":
                continue
            kind = "point_light"
            if o.data.type not in ("POINT", "SPOT"):
                problems.append(("WARNING", f"{o.name}: only point and spot lights are exported ({o.data.type} skipped; sun/sky are edited in MkRender)"))
                continue
            to_srgb = lambda v: v * 12.92 if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055  # engine colors are sRGB
            extra = [("color", format_field({"type": "color"}, tuple(to_srgb(v) for v in o.data.color))),
                     ("intensity", num(o.data.energy / watts_per_intensity))]
            if o.data.use_custom_distance:
                extra.append(("range", num(o.data.cutoff_distance)))
            if o.data.type == "SPOT":
                known = kinds.get(kind, {}).get("fields", {})
                if "spotAngle" not in known:
                    problems.append(("WARNING", f"{o.name}: this project's point_light has no spotAngle field, skipped (update kinds.txt)"))
                    continue
                half = math.degrees(o.data.spot_size) / 2
                if half > 88:
                    problems.append(("WARNING", f"{o.name}: a cone of {half * 2:.0f} degrees is too wide for a spot light, 176 is used"))
                rotation = engine_look_quat(quat)  # Blender spots shine along -Z, engine spots along +Z
                spot = [("spotAngle", num(min(half, 88))), ("spotSoftness", num(o.data.spot_blend)),
                        ("castShadow", "true" if o.data.use_shadow else "false"), ("lightSize", num(o.data.shadow_soft_size))]
                extra += [f for f in spot if f[0] in known]
        elif o.type == "CAMERA":
            if rule != "obj_":
                continue
            kind = "virtual_camera"
            rotation = engine_look_quat(quat)  # Blender cameras look along -Z, engine cameras along +Z
            aspect = scene.render.resolution_x / max(scene.render.resolution_y, 1)
            if o.data.sensor_fit == "VERTICAL" or (o.data.sensor_fit == "AUTO" and aspect < 1):
                vfov = o.data.angle_y
            else:  # the sensor width fits the render width
                vfov = 2 * math.atan(math.tan(o.data.angle_x / 2) / aspect)
            extra = [("body", "Fixed"), ("fov", num(math.degrees(vfov)))]
        elif rule == "col_":
            kind, box_like = "solid", True
        elif rule == "art_":
            kind = "decoration"
            model = o.get("mealkit_model", "")
            if not model and o.instance_type == "COLLECTION" and o.instance_collection:
                model = f"models/{o.instance_collection.name}.glb"
            if not model:
                problems.append(("WARNING", f"{o.name}: art object without mealkit_model, skipped"))
                continue
        elif rule == "scatter_":
            kind = "scatter"
            if o.type != "MESH":
                problems.append(("ERROR", f"{o.name}: a scatter layer must be a mesh (its vertices are the instances)"))
                continue
            ev = o.evaluated_get(depsgraph)
            mesh = ev.to_mesh()
            yaws = mesh.attributes.get("yaw")
            scales = mesh.attributes.get("scale")
            points = []
            for i, v in enumerate(mesh.vertices):
                x, y, z = to_engine_vec(mw @ v.co)
                yaw = yaws.data[i].value if yaws and yaws.data_type == "FLOAT" else 0.0
                sc = scales.data[i].value if scales and scales.data_type == "FLOAT" else 1.0
                points.append((x, y, z, yaw, sc if sc > 0 else 1.0))
            ev.to_mesh_clear()
            rel = f"terrain/{scene_name}_{safe_name(o.name)}.scatter"
            files.append((rel, scatter_text(points).encode("utf-8")))
            extra = [("file", rel)]
            # The entity itself sits at the origin; instances carry their own positions
            position, scale, rotation = (0.0, 0.0, 0.0), (1.0, 1.0, 1.0), (0.0, 0.0, 0.0, 1.0)
            problems.append(("INFO", f"{o.name}: {len(points)} scatter instances"))
        elif rule == "terrain_":
            kind = "terrain"
            if o.type != "MESH":
                problems.append(("ERROR", f"{o.name}: a terrain must be a mesh"))
                continue
            ev = o.evaluated_get(depsgraph)
            mesh = ev.to_mesh()
            pts = [mw @ v.co for v in mesh.vertices]
            ev.to_mesh_clear()
            if not pts:
                problems.append(("ERROR", f"{o.name}: terrain mesh is empty"))
                continue
            lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
            hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
            n = int(o.get("mealkit_resolution", 129))
            n = max(2, min(n, 2049))
            height = max(hi.z - lo.z, 1e-3)
            inv = mw.inverted()
            samples = []
            ev = o.evaluated_get(depsgraph)
            top = hi.z + 1.0
            eps = 1e-4 * max(hi.x - lo.x, hi.y - lo.y, 1.0)
            for r in range(n):  # engine z = Blender y, so row 0 is the smallest y; the grid is in world space, so a rotated terrain is sampled as it looks from above
                by = lo.y + (hi.y - lo.y) * r / (n - 1)
                by = min(max(by, lo.y + eps), hi.y - eps)  # rays exactly on the mesh border can slip through
                for c in range(n):
                    bx = lo.x + (hi.x - lo.x) * c / (n - 1)
                    bx = min(max(bx, lo.x + eps), hi.x - eps)
                    origin = inv @ Vector((bx, by, top))
                    direction = (inv.to_3x3() @ Vector((0, 0, -1))).normalized()
                    ok, loc, _, _ = ev.ray_cast(origin, direction, depsgraph=depsgraph)
                    h = (mw @ loc).z - lo.z if ok else 0.0
                    samples.append(max(0, min(65535, int(round(h / height * 65535)))))
            rel = f"terrain/{scene_name}_{safe_name(o.name)}.png"
            files.append((rel, png16_gray(samples, n)))
            extra = [("heightmap", rel)]
            center = (lo + hi) / 2
            position = to_engine_vec(center)
            scale = (hi.x - lo.x, height, hi.y - lo.y)
            rotation = (0.0, 0.0, 0.0, 1.0)
            problems.append(("INFO", f"{o.name}: {n}x{n} heightmap, {height:.2f} m tall"))
        else:  # obj_
            kind = o.get("mealkit_kind", "") or kind_of_name(o.name, kinds) or hint
            if not kind or kind not in kinds:
                problems.append(("ERROR", f"{o.name}: unknown object kind '{kind or hint or o.name}' "
                                          f"(name it obj_<Kind>, set mealkit_kind, or start the object name with a kind)"))
                continue

        if kind not in kinds:
            problems.append(("ERROR", f"{o.name}: kind '{kind}' is not in kinds.txt (build the game's editor kinds first)"))
            continue
        spec = kinds[kind]
        is_area = "area" in spec["flags"]
        if rule not in ("scatter_", "terrain_"):
            if box_like or (is_area and o.type not in {"LIGHT", "CAMERA"}):
                if o.type == "EMPTY":
                    center_local = Vector((0, 0, 0))
                    size = Vector((abs(scl.x), abs(scl.y), abs(scl.z))) * (o.empty_display_size * 2 if o.empty_display_type == "CUBE" else 1)
                else:
                    corners = [Vector(c) for c in o.bound_box]
                    lo = Vector((min(c.x for c in corners), min(c.y for c in corners), min(c.z for c in corners)))
                    hi = Vector((max(c.x for c in corners), max(c.y for c in corners), max(c.z for c in corners)))
                    center_local = (lo + hi) / 2
                    size = Vector(((hi.x - lo.x) * abs(scl.x), (hi.y - lo.y) * abs(scl.y), (hi.z - lo.z) * abs(scl.z)))
                position = to_engine_vec(mw @ center_local)
                scale = (size.x, size.z, size.y)
            else:
                position = to_engine_vec(pos)
                scale = (abs(scl.x), abs(scl.z), abs(scl.y))

        fields = dict(extra)
        for fname in spec["fields"]:
            if fname in o.keys():
                try:
                    value = o[fname]
                    fields[fname] = format_field(spec["fields"][fname], value.to_list() if hasattr(value, "to_list") else value)
                except (ValueError, TypeError) as ex:
                    problems.append(("ERROR", f"{o.name}: field {fname}: {ex}"))
        for fname, _ in extra:
            if fname not in spec["fields"]:
                problems.append(("ERROR", f"{o.name}: kind {kind} has no field '{fname}' in kinds.txt"))
        known = set(spec["fields"]) | {"mealkit_kind", "mealkit_model", "mealkit_flags", "mealkit_resolution"}
        for key in o.keys():
            if key.startswith("_") or key in known or key.startswith("cycles"):
                continue
            problems.append(("WARNING", f"{o.name}: property '{key}' is not a field of {kind}"))
        c = o.color
        color = "FF{:02X}{:02X}{:02X}".format(*(max(0, min(255, int(round(v * 255)))) for v in c[:3]))
        entities.append({"id": 0, "name": o.name, "kind": kind, "position": position, "rotation": rotation,
                         "scale": scale, "color": color, "flags": flags, "model": model,
                         "fields": [(k, fields[k]) for k in spec["fields"] if k in fields],
                         "parent_name": o.parent.name if o.parent else "", "_world": engine_matrix(position, rotation, scale)})

    # Parents: a Blender parent that was exported becomes the engine parent; positions turn into parent-relative ones
    by_name = {e["name"]: e for e in entities}
    for e in entities:
        pn = e["parent_name"]
        if pn and pn not in by_name:
            problems.append(("WARNING", f"{e['name']}: parent '{pn}' is not exported, entity placed at the top level"))
            e["parent_name"] = ""
    depth_guard = {}
    for e in entities:
        if not e["parent_name"]:
            continue
        chain, cur = 0, e
        while cur["parent_name"] and chain < len(entities):
            cur, chain = by_name[cur["parent_name"]], chain + 1
        if chain >= len(entities):
            problems.append(("ERROR", f"{e['name']}: parent cycle"))
            e["parent_name"] = ""
            continue
        local = by_name[e["parent_name"]]["_world"].inverted() @ e["_world"]
        p, q, sc = local.decompose()
        back = Matrix.LocRotScale(p, q, sc)
        if any(abs(back[r][c] - local[r][c]) > 1e-3 for r in range(4) for c in range(4)):
            problems.append(("WARNING", f"{e['name']}: sheared against its parent (rotated child under a non-uniformly scaled parent), shear dropped"))
        e["position"], e["rotation"], e["scale"] = (p.x, p.y, p.z), (q.x, q.y, q.z, q.w), (sc.x, sc.y, sc.z)
        depth_guard[e["name"]] = True
    for e in entities:
        e.pop("_world", None)
    return entities, files, problems


def bpy_context_depsgraph(scene):
    import bpy
    return bpy.context.evaluated_depsgraph_get()


def sidecar_path(project, scene_name):
    return os.path.join(project, "art", scene_name + SIDECAR)


def write_scene(project, scene_name, entities, files=()):
    scene_path = os.path.join(project, "assets", "scenes", scene_name + ".scene")
    old = ""
    owned = {}
    if os.path.isfile(scene_path):
        with open(scene_path, encoding="utf-8") as f:
            old = f.read()
        side = sidecar_path(project, scene_name)
        if os.path.isfile(side):
            with open(side, encoding="utf-8") as f:
                owned = json.load(f).get("entities", {})
    text, new_owned = merge_scene(old, owned, entities)
    os.makedirs(os.path.dirname(scene_path), exist_ok=True)
    with open(scene_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    for rel, data in files:
        target = os.path.join(project, "assets", rel)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        with open(target, "wb") as f:
            f.write(data)
    os.makedirs(os.path.dirname(sidecar_path(project, scene_name)), exist_ok=True)
    with open(sidecar_path(project, scene_name), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"note": "Entities written by the MealKit Blender export (name -> id). Re-export replaces only these.",
                   "entities": new_owned}, f, indent=1)
    return scene_path, len(entities), len(owned)

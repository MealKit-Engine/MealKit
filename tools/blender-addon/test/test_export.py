# Automated add-on test (check.ps1 "Blender add-on export"): runs Blender without a window
#   blender -b --factory-startup --python tools/blender-addon/test/test_export.py -- <temp folder>
# Creates a box with a textured material and a vertex-colored sphere in a temp project (mealkit.project + art/test.blend), and checks the check warnings and the exported .glb.
import json
import os
import struct
import sys

import bpy

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(here))
import mealkit  # noqa: E402

failures = []


def expect(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        failures.append(what)


def main():
    root = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
    os.makedirs(os.path.join(root, "art"), exist_ok=True)
    with open(os.path.join(root, "mealkit.project"), "w", encoding="utf-8") as f:
        f.write("name addontest\n")

    mealkit.register()
    bpy.ops.object.select_all(action="SELECT")  # clears the default scene (box/camera/light)
    bpy.ops.object.delete()

    # A box with a textured material (warning), a sphere using vertex color as base color (supported)
    bpy.ops.mesh.primitive_cube_add(size=2)
    cube = bpy.context.active_object
    textured = bpy.data.materials.new("Textured")
    tex = textured.node_tree.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.new("checker", 64, 64, alpha=False)
    tex.image.generated_type = "COLOR_GRID"
    tex.image.pack()
    bsdf = textured.node_tree.nodes["Principled BSDF"]
    textured.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    cube.data.materials.append(textured)

    bpy.ops.mesh.primitive_uv_sphere_add(radius=1, location=(3, 0, 0))
    sphere = bpy.context.active_object
    colors = sphere.data.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
    for c in colors.data:
        c.color = (1.0, 0.2, 0.1, 1.0)
    painted = bpy.data.materials.new("Painted")
    attr = painted.node_tree.nodes.new("ShaderNodeVertexColor")
    attr.layer_name = "Col"
    painted.node_tree.links.new(attr.outputs["Color"], painted.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
    sphere.data.materials.append(painted)

    # Style preset material features: the panel's Add button (operator) creates custom properties = glTF extras. Wind strength is vertex alpha
    for c in colors.data:
        c.color = (1.0, 0.2, 0.1, 0.5)
    # Surface shader: picked from the project's assets/shaders, exported as the string extra mealkit_surface
    os.makedirs(os.path.join(root, "assets", "shaders"), exist_ok=True)
    with open(os.path.join(root, "assets", "shaders", "lava.surface.hlsl"), "w", encoding="utf-8") as f:
        f.write("//@param color tint 1 0.5 0\n//@param float glow 5 range(0, 20)\n//@param data crust textures/crust.png\nSurface surf(SurfaceInput input) { return input.base; }\n")
    bpy.context.scene.mealkit.project = root
    expect(mealkit.surface_shaders(bpy.context) == ["lava"], "surface shaders are listed from the project")
    with bpy.context.temp_override(material=painted):
        bpy.ops.mealkit.surface_set(shader="lava")
    expect(painted.get("mealkit_surface") == "lava", "surface shader set on the material")
    expect(painted.get("mealkit_param_glow") == 5.0 and list(painted["mealkit_param_tint"]) == [1.0, 0.5, 0.0],
           "shader parameters added at their defaults")
    expect(painted.get("mealkit_param_crust") == "textures/crust.png", "texture parameter added with its default path")
    os.makedirs(os.path.join(root, "assets", "textures"), exist_ok=True)
    with bpy.context.temp_override(material=painted):
        bpy.ops.mealkit.surface_texture(key="mealkit_param_crust", filepath=os.path.join(root, "assets", "textures", "other.png"))
    expect(painted["mealkit_param_crust"] == "textures/other.png", "picked texture stored relative to assets")
    bpy.context.window_manager.clipboard = '{"mealkit_param_glow": 7.5, "mealkit_other": 1}'
    if bpy.context.window_manager.clipboard:  # no clipboard in background mode on some systems
        with bpy.context.temp_override(material=painted):
            bpy.ops.mealkit.surface_paste()
        expect(painted["mealkit_param_glow"] == 7.5 and "mealkit_other" not in painted, "Look Dev values pasted")
    else:
        painted["mealkit_param_glow"] = 7.5
    os.makedirs(os.path.join(root, "build", "editor"), exist_ok=True)
    with open(os.path.join(root, "build", "editor", "surfaces.txt"), "w", encoding="utf-8") as f:
        f.write("@format surface-report 1\nshader lava 420 300 0 4\n")
    expect(mealkit.surface_report(bpy.context, "lava") == ["420 instructions (budget 300)"], "budget warning read from the editor's report")
    bpy.context.scene.mealkit.project = ""
    features = {f["key"]: f for f in mealkit.schema()["materialFeatures"]}
    sphere.active_material = painted
    bpy.context.view_layer.objects.active = sphere
    for key in ("outline", "outlineColor", "wind"):
        with bpy.context.temp_override(material=painted):
            bpy.ops.mealkit.feature_add(key="mealkit_" + key, value=json.dumps(features[key]["default"]),
                                        color=features[key]["color"])
    painted["mealkit_outline"] = 0.04
    expect(painted.id_properties_ui("mealkit_outlineColor").as_dict().get("subtype") == "COLOR", "color feature uses a color picker")

    blend =os.path.join(root, "art", "props.blend")
    bpy.ops.wm.save_as_mainfile(filepath=blend)

    expect(mealkit.find_project(blend) == root, "project found from art/props.blend")
    expect(mealkit.target_path(bpy.context) == os.path.join(root, "assets", "models", "props.glb"),
           "target is assets/models/props.glb")

    bpy.ops.mealkit.check()
    texts = [(p.level, p.text) for p in bpy.context.scene.mealkit.problems]
    for t in texts:
        print("     ", t)
    expect(not any("Textured" in t for _, t in texts), "base color image texture is supported")
    expect(not any("Painted" in t for _, t in texts), "vertex color material is supported")
    expect(not any(l == "ERROR" for l, _ in texts), "no errors")

    result = bpy.ops.mealkit.export()
    path = os.path.join(root, "assets", "models", "props.glb")
    expect(result == {"FINISHED"} and os.path.isfile(path), "exported props.glb")
    if os.path.isfile(path):
        with open(path, "rb") as f:
            data = f.read()
        magic, _, _ = struct.unpack_from("<4sII", data, 0)
        length, kind = struct.unpack_from("<I4s", data, 12)
        gltf = json.loads(data[20:20 + length])
        prims = [p for m in gltf.get("meshes", []) for p in m["primitives"]]
        expect(magic == b"glTF" and kind == b"JSON", "binary glTF")
        expect(len(prims) == 2, "two primitives")
        expect(any("COLOR_0" in p["attributes"] for p in prims), "vertex colors exported as COLOR_0")
        expect(any("TEXCOORD_0" in p["attributes"] for p in prims), "texture coordinates exported")
        expect(len(gltf.get("images", [])) == 1, "the texture image is in the .glb")
        mats = {m.get("name"): m for m in gltf.get("materials", [])}
        extras = mats.get("Painted", {}).get("extras", {})
        expect(extras.get("mealkit_outline") == 0.04 and len(extras.get("mealkit_outlineColor", [])) == 3
               and "mealkit_wind" in extras, "material features exported as extras")
        expect(any(m.get("extras", {}).get("mealkit_surface") == "lava" for m in mats.values()), "surface shader exported as an extra")
        expect(extras.get("mealkit_param_glow") == 7.5 and len(extras.get("mealkit_param_tint", [])) == 3,
               "shader parameters exported as extras")
        expect(extras.get("mealkit_param_crust") == "textures/other.png", "texture parameter exported as a path")
        accessors = gltf.get("accessors", [])
        colored = [p for p in prims if "COLOR_0" in p["attributes"]]
        expect(bool(colored) and accessors[colored[0]["attributes"]["COLOR_0"]]["type"] == "VEC4",
               "vertex color alpha (wind amount) exported")

    # Model kind: the first folder of the name
    bpy.context.scene.mealkit.model_name = "props/heavy"
    expect(mealkit.model_kind("props/heavy")["folder"] == "props" and mealkit.model_kind("characters/hero")["folder"] == "characters"
           and mealkit.model_kind("crate")["folder"] == "props", "model kind from the folder")
    bpy.ops.mealkit.export()
    expect(os.path.isfile(os.path.join(root, "assets", "models", "props", "heavy.glb")), "exported into models/props/")

    # Shape keys (faces) and a cloth material: exported as morph targets with their names, the paint in the vertex colors' alpha
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    bpy.ops.mesh.primitive_uv_sphere_add(radius=1)
    head = bpy.context.active_object
    head.shape_key_add(name="Basis")
    smile = head.shape_key_add(name="smile")
    smile.data[0].co.z += 0.25
    head.modifiers.new("Smooth", "SUBSURF")
    flag_material = bpy.data.materials.new("Flag")
    with bpy.context.temp_override(material=flag_material):
        bpy.ops.mealkit.feature_add(key="mealkit_cloth", value="0.5", color=False)
    bpy.ops.mesh.primitive_grid_add(x_subdivisions=8, y_subdivisions=8, size=2, location=(4, 0, 0))
    flag = bpy.context.active_object
    flag.data.materials.append(flag_material)
    bpy.context.scene.mealkit.model_name = "characters/face"
    bpy.ops.mealkit.check()
    texts = [p.text for p in bpy.context.scene.mealkit.problems]
    expect(any("Smooth" in t and "apply" in t for t in texts), "a modifier next to shape keys is warned about")
    expect(any("top edge" in t for t in texts), "cloth without paint is explained")
    expect(bpy.ops.mealkit.export() == {"FINISHED"}, "exported the face")
    with open(os.path.join(root, "assets", "models", "characters", "face.glb"), "rb") as f:
        data = f.read()
    gltf = json.loads(data[20:20 + struct.unpack_from("<I", data, 12)[0]])
    faces = [m for m in gltf["meshes"] if m.get("extras", {}).get("targetNames") == ["smile"]]
    expect(len(faces) == 1 and "NORMAL" in faces[0]["primitives"][0]["targets"][0], "shape key exported with its name and normals")
    expect(any("mealkit_cloth" in m.get("extras", {}) for m in gltf["materials"]), "cloth exported as an extra")
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)

    # Cut into pieces: closed pieces that fill the same space, exported with the property the engine reads, the whole next to them
    import bmesh
    bpy.ops.mesh.primitive_cube_add(size=2, location=(1, 2, 3), scale=(1, 0.5, 1.5))
    crate = bpy.context.active_object
    crate.name = "Crate"
    crate.data.materials.append(bpy.data.materials.new("Outside"))
    settings = bpy.context.scene.mealkit
    settings.piece_count = 10
    settings.piece_inside = bpy.data.materials.new("Inside")
    expect(bpy.ops.mealkit.cut() == {"FINISHED"} and bpy.ops.mealkit.cut() == {"FINISHED"}, "cut, and cut again")
    pieces = list(bpy.data.collections["Crate pieces"].objects)
    expect(len(pieces) == 10 and all(p.get("mealkit_piece") == 1 for p in pieces), "ten marked pieces, the first ones replaced")
    volume, closed = 0.0, True
    for p in pieces:
        bm = bmesh.new()
        bm.from_mesh(p.data)
        volume += bm.calc_volume(signed=True)
        closed = closed and all(e.is_manifold for e in bm.edges)
        bm.free()
    expect(closed and abs(volume - 6.0) < 1e-3, "pieces are closed and fill the object")
    settings.model_name = "props/crate"
    bpy.ops.mealkit.check()
    texts = [p.text for p in settings.problems]
    expect("Breaks into 10 pieces" in texts and "1 object(s) become one model, 12 triangles" in texts, "the check counts pieces apart")
    expect(bpy.ops.mealkit.export() == {"FINISHED"}, "exported the crate")
    with open(os.path.join(root, "assets", "models", "props", "crate.glb"), "rb") as f:
        data = f.read()
    gltf = json.loads(data[20:20 + struct.unpack_from("<I", data, 12)[0]])
    marked = [n for n in gltf["nodes"] if n.get("extras", {}).get("mealkit_piece") == 1]
    expect(len(marked) == 10 and len(gltf["nodes"]) == 11, "pieces exported with their mark")
    expect(any(m["name"] == "Inside" for m in gltf["materials"]), "cut faces have the inside material")
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)

    # Whole-scene export: kinds.txt from the project, collections by name rule, re-export keeps MkRender-added entities
    os.makedirs(os.path.join(root, "build", "editor"), exist_ok=True)
    with open(os.path.join(root, "build", "editor", "kinds.txt"), "w", encoding="utf-8") as f:
        f.write("@format object-kinds 1\n\nkind solid\nlabel Solid box\n\nkind decoration\nlabel Decoration\nflags cosmetic\n\n"
                "kind HerbSource\nlabel Herb\nflags marker\nfield herb\ntype enum\ndefault Moss\nlabel Herb\nenum Moss Reed\n"
                "field amount\ntype int\ndefault 3\nlabel Amount\n\nkind Barrier\nlabel Barrier\nflags area\n\n"
                "kind point_light\nlabel Light\nflags marker cosmetic\nfield color\ntype color\ndefault #FFFFFF\nlabel Color\n"
                "field intensity\ntype float\ndefault 3\nlabel I\nfield range\ntype float\ndefault 6\nlabel R\n"
                "field spotAngle\ntype float\ndefault 0\nlabel S\nfield spotSoftness\ntype float\ndefault 0.3\nlabel S\n"
                "field castShadow\ntype bool\ndefault false\nlabel C\nfield cookie\ntype string\nlabel C\n\n"
                "kind terrain\nlabel Terrain\nfield heightmap\ntype string\nlabel H\n\n"
                "kind scatter\nlabel Scatter\nflags cosmetic\nfield model\ntype string\nlabel M\nfield file\ntype string\nlabel F\n\n"
                "kind virtual_camera\nlabel Cam\nflags marker cosmetic\nfield body\ntype enum\ndefault ThirdPerson\nlabel B\nenum ThirdPerson Fixed\n"
                "field fov\ntype float\ndefault 0\nlabel F\n")
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)

    def coll(name):
        c = bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(c)
        return c

    def put(c, name, location, size=None, empty=False):
        if empty:
            o = bpy.data.objects.new(name, None)
        else:
            bpy.ops.mesh.primitive_cube_add(size=1, location=location)
            o = bpy.context.active_object
            for old in o.users_collection:
                old.objects.unlink(o)
            o.name = name
            o.dimensions = size or (1, 1, 1)
        o.location = location
        c.objects.link(o)
        return o

    put(coll("col_walls"), "Wall A", (1, 2, 3), (4, 0.5, 2))
    herb = put(coll("obj_HerbSource"), "HerbSource.001", (5, 0, 0), empty=True)
    herb["herb"] = "Reed"
    herb["amount"] = 7
    herb["bogus"] = 1
    lamp = put(bpy.data.collections["obj_HerbSource"], "point_light lamp", (0, 0, 2), empty=True)
    lamp["color"] = (1.0, 0.5, 0.0)
    put(coll("obj_Barrier"), "Gate", (0, 3, 0), (2, 1, 3))
    art = put(coll("art_props"), "Tree", (2, 2, 0), empty=True)
    art["mealkit_model"] = "models/props/tree.glb"
    bpy.context.scene.mealkit.scene_name = "swamp"

    expect(bpy.ops.mealkit.export_scene() == {"FINISHED"}, "scene export finishes")
    scene_path = os.path.join(root, "assets", "scenes", "swamp.scene")
    text = open(scene_path, encoding="utf-8").read()
    expect("@format scene 4" in text and text.count("\nentity\n") == 5, "five entities written")
    expect("name Wall A\nkind solid\nposition 1 3 2\nrotation 0 0 0 1\nscale 4 2 0.5\n" in text, "box: engine position/scale from the bounds (x, z, y)")
    expect("kind HerbSource" in text and "field herb Reed" in text and "field amount 7" in text, "kind from collection, fields from properties")
    expect("kind point_light" in text and "field color #FF8000" in text, "kind from object name, color field as hex")
    expect("kind Barrier" in text and "scale 2 3 1" in text, "area kind uses the bounding box")
    expect("kind decoration" in text and "model models/props/tree.glb" in text, "art object becomes a decoration")
    expect(any("bogus" in p.text for p in bpy.context.scene.mealkit.problems), "unknown property warned")

    with open(scene_path, "a", encoding="utf-8") as f:  # an entity added in MkRender
        f.write("\nentity\nid 99\nname Added in MkRender\nkind solid\nposition 0 0 0\nrotation 0 0 0 1\nscale 1 1 1\ncolor FFFFFFFF\nflags 0\nend\n")
    bpy.data.objects["Wall A"].location.x = 9
    bpy.data.objects.remove(bpy.data.objects["Tree"])
    expect(bpy.ops.mealkit.export_scene() == {"FINISHED"}, "re-export finishes")
    text = open(scene_path, encoding="utf-8").read()
    expect("name Added in MkRender" in text and "id 99\n" in text, "MkRender entity kept")
    expect(text.count("name Wall A") == 1 and "position 9 3 2" in text and "Tree" not in text, "Blender entities replaced, removed object gone")
    ids = [l for l in text.splitlines() if l.startswith("id ")]
    expect(len(ids) == len(set(ids)) == 5, "ids unique")
    # Terrain (a ramp: height 0..2 along Blender x), scatter (vertices), parent, light, camera
    bpy.ops.mesh.primitive_grid_add(x_subdivisions=8, y_subdivisions=8, size=10, location=(0, 0, 0))
    ground = bpy.context.active_object
    for old in ground.users_collection:
        old.objects.unlink(ground)
    ground.name = "Ground"
    for v in ground.data.vertices:
        v.co.z = (v.co.x + 5) / 10 * 2
    coll("terrain_main").objects.link(ground)
    ground["mealkit_resolution"] = 17
    pts = bpy.data.meshes.new("pts")
    pts.from_pydata([(1, 2, 0.5), (-3, 4, 0.0)], [], [])
    grass = bpy.data.objects.new("Grass", pts)
    grass["model"] = "models/props/grass.glb"
    coll("scatter_grass").objects.link(grass)
    sun_lamp = bpy.data.objects.new("Torch", bpy.data.lights.new("Torch", "POINT"))
    sun_lamp.data.energy = 1000
    sun_lamp.data.color = (1.0, 0.0, 0.0)
    sun_lamp.data.use_custom_distance = True
    sun_lamp.data.cutoff_distance = 8
    sun_lamp.location = (0, 0, 3)
    bpy.data.collections["obj_Barrier"].objects.link(sun_lamp)
    spot = bpy.data.objects.new("Beam", bpy.data.lights.new("Beam", "SPOT"))
    spot.data.energy = 400
    spot.data.spot_size = 1.0471975512  # 60 degrees
    spot.data.spot_blend = 0.25
    spot.data.use_shadow = True
    spot["cookie"] = "textures/window.png"
    bpy.data.collections["obj_Barrier"].objects.link(spot)
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
    bpy.data.collections["obj_Barrier"].objects.link(cam)
    child = put(bpy.data.collections["obj_Barrier"], "Barrier child", (0, 3, 4), (1, 1, 1))
    child.parent = bpy.data.objects["Gate"]
    child.matrix_parent_inverse = bpy.data.objects["Gate"].matrix_world.inverted()
    bpy.context.view_layer.update()
    expect(bpy.ops.mealkit.export_scene() == {"FINISHED"}, "export with terrain, scatter, light, camera, parent")
    text = open(scene_path, encoding="utf-8").read()
    png = open(os.path.join(root, "assets", "terrain", "swamp_Ground.png"), "rb").read()
    w, h, depth, ctype = struct.unpack(">IIBB", png[16:26])
    expect((w, h, depth, ctype) == (17, 17, 16, 0), "terrain heightmap is a 17x17 16-bit grayscale PNG")
    import zlib
    idat = png[png.index(b"IDAT") + 4:png.index(b"IEND") - 8]
    raw = zlib.decompress(idat)
    row = struct.unpack(">17H", raw[1:1 + 34])  # first row, engine x grows with Blender x: 0 .. 65535
    expect(row[0] < 700 and row[-1] > 64800 and row[8] > 31000 and row[8] < 34500, "terrain heights follow the mesh")
    expect("kind terrain\nposition 0 1 0\nrotation 0 0 0 1\nscale 10 2 10\n" in text and "field heightmap terrain/swamp_Ground.png" in text,
           "terrain entity box and heightmap field")
    scatter = open(os.path.join(root, "assets", "terrain", "swamp_Grass.scatter"), encoding="utf-8").read()
    expect("@format scatter 1" in scatter and "i 1.000 0.500 2.000 0.000 1.000" in scatter, "scatter instances in engine space")
    expect("field file terrain/swamp_Grass.scatter" in text and "field model models/props/grass.glb" in text, "scatter entity fields")
    expect("name Torch\nkind point_light" in text and "field color #FF0000" in text and "field intensity 5" in text
           and "field range 8" in text, "point light color, intensity and range")
    torch = text.split("name Torch\n")[1].split("\n\n")[0]
    expect("spotAngle" not in torch and "castShadow" not in torch, "a point light is written as before")
    beam = text.split("name Beam\n")[1].split("\n\n")[0]
    expect("kind point_light" in beam and "field intensity 2\n" in beam + "\n" and "field spotAngle 30" in beam and "field spotSoftness 0.25" in beam
           and "field castShadow true" in beam and "field cookie textures/window.png" in beam, "spot light cone, shadow and cookie")
    expect("lightSize" not in beam, "a field the project's kind doesn't have isn't written")
    expect("name Cam\nkind virtual_camera" in text and "field body Fixed" in text and "field fov 22.89" in text, "camera becomes a fixed virtual camera")
    # The camera at the default rotation looks down -Z in Blender; the engine camera must look along its local +Z onto the same thing
    import mathutils
    rot = [l for l in text.split("name Cam\n")[1].splitlines() if l.startswith("rotation ")][0].split()[1:]
    q = mathutils.Quaternion((float(rot[3]), float(rot[0]), float(rot[1]), float(rot[2])))
    look = q @ mathutils.Vector((0, 0, 1))
    up = q @ mathutils.Vector((0, 1, 0))
    expect((look - mathutils.Vector((0, -1, 0))).length < 1e-4 and (up - mathutils.Vector((0, 0, 1))).length < 1e-4,
           "camera looks the way the Blender camera does (engine left-handed axes)")
    beam_rot = [l for l in beam.splitlines() if l.startswith("rotation ")][0]
    expect(beam_rot == "rotation " + " ".join(rot), "a spot light shines the way the Blender camera with its rotation looks")
    gate_id = [l for l in text.split("name Gate")[0].splitlines() if l.startswith("id ")][-1][3:]
    expect(f"name Barrier child\nkind Barrier\nparent {gate_id}\nposition 0 1.333333 0\nrotation 0 0 0 1\nscale 0.5 0.333333 1\n" in text,
           "child is stored parent-relative with the parent's id")

    # Shear: a rotated child under a non-uniformly scaled parent can't be stored as position/rotation/scale; light watts setting
    skew_parent = put(bpy.data.collections["obj_Barrier"], "Skew parent", (20, 0, 0), (1, 1, 1))
    skew_child = put(bpy.data.collections["obj_Barrier"], "Skew child", (20, 0, 0), (1, 1, 1))
    skew_child.parent = skew_parent
    skew_child.rotation_euler = (0, 0, 0.7)
    skew_parent.scale = (3, 1, 1)
    bpy.context.view_layer.update()
    bpy.context.scene.mealkit.light_watts = 100.0
    expect(bpy.ops.mealkit.export_scene() == {"FINISHED"}, "export with a sheared child")
    texts = [p.text for p in bpy.context.scene.mealkit.problems]
    expect(any("Skew child" in t and "sheared" in t for t in texts), "shear is warned")
    expect("field intensity 10" in open(scene_path, encoding="utf-8").read(), "watts per intensity setting scales light intensity")
    bpy.data.objects.remove(skew_child)
    bpy.data.objects.remove(skew_parent)
    bpy.data.objects.remove(bpy.data.objects["Gate"])
    bpy.data.collections["obj_Barrier"].name = "obj_Nope"
    bpy.data.objects.new("Mystery", None)
    bpy.data.collections["obj_Nope"].objects.link(bpy.data.objects["Mystery"])
    try:
        refused = bpy.ops.mealkit.export_scene() == {"CANCELLED"}
    except RuntimeError as e:
        refused = "unknown object kind" in str(e)
    expect(refused, "unknown kind blocks the export")

    # Nothing is exported if there's nothing
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete()
    try:  # operators that report errors raise exceptions when called from Python
        refused = bpy.ops.mealkit.export() == {"CANCELLED"}
    except RuntimeError as e:
        refused = "Nothing to export" in str(e)
    expect(refused, "empty scene is not exported")

    mealkit.unregister()


try:
    main()
except Exception as e:  # test script errors count as failures too
    import traceback
    traceback.print_exc()
    failures.append(str(e))
print("BLENDER ADDON " + ("FAIL" if failures else "ok"))
sys.stdout.flush()
os._exit(1 if failures else 0)

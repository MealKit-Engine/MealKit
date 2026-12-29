# MealKit Blender add-on (docs/ROADMAP.md stage 2 "Blender export add-on", same role as the Penpot plugin).
# - Checks the scene against the engine's supported range schema (schema.json; a unit test checks it matches the engine's asset::modelSchemaJson)
# - Exports to the project's assets/models/<name>.glb with fixed settings in one click (the editor's asset hot reload picks it up immediately)
# - Exports whole scenes (collections col_/obj_/art_/scatter_ -> assets/scenes/<name>.scene, scene_export.py)
# - Cuts an object into pieces for models that break (fracture.py)
# - Shows engine material features (materialFeatures in the schema) in the material panel and writes them as custom properties = glTF extras
# Blender-side text is English (kept the same as the Blender UI language; Korean explanations are in the docs repo)
import json
import os

import bpy

from . import checks, fracture, scene_export

SCHEMA = None


def schema():
    global SCHEMA
    if SCHEMA is None:
        with open(os.path.join(os.path.dirname(__file__), "schema.json"), encoding="utf-8") as f:
            SCHEMA = json.load(f)
    return SCHEMA


def find_project(start):
    """The folder containing mealkit.project, walking up from the .blend file's folder (sources usually live in <project>/art/)."""
    folder = os.path.dirname(os.path.abspath(start)) if start else ""
    while folder:
        if os.path.isfile(os.path.join(folder, "mealkit.project")):
            return folder
        parent = os.path.dirname(folder)
        if parent == folder:
            break
        folder = parent
    return ""


def project_folder(context):
    override = context.scene.mealkit.project
    if override:
        return bpy.path.abspath(override)
    return find_project(bpy.data.filepath)


def model_name(context):
    name = context.scene.mealkit.model_name.strip()
    if not name and bpy.data.filepath:
        name = os.path.splitext(os.path.basename(bpy.data.filepath))[0]
    return name


def target_path(context):
    project = project_folder(context)
    name = model_name(context)
    if not project or not name:
        return ""
    model = schema()["model"]
    return os.path.join(project, "assets", model["folder"], name + "." + model["format"])


def model_kind(name):
    """Model kind: the first folder under assets/models/ (same as the engine's asset::modelKind). otherFolders if not a kind folder."""
    kinds = schema()["modelKinds"]
    first = name.replace("\\", "/").split("/")[0] if "/" in name.replace("\\", "/") else ""
    for kind in kinds["kinds"]:
        if kind["folder"] == first:
            return kind
    return next(k for k in kinds["kinds"] if k["folder"] == kinds["otherFolders"])


def export_objects(context):
    use_selection = context.scene.mealkit.selection_only
    objects = context.selected_objects if use_selection else context.visible_objects
    return [o for o in objects if o.type in {"MESH", "CURVE", "SURFACE", "META", "FONT"}]


def scene_name(context):
    name = context.scene.mealkit.scene_name.strip()
    if not name and bpy.data.filepath:
        name = os.path.splitext(os.path.basename(bpy.data.filepath))[0]
    return name


def load_kinds(project):
    path = os.path.join(project, "build", "editor", "kinds.txt")
    if not os.path.isfile(path):
        return None
    with open(path, encoding="utf-8") as f:
        return scene_export.parse_kinds(f.read())


def run_checks(context):
    problems = []
    if not project_folder(context):
        problems.append(("ERROR", "No MealKit project: save the .blend inside a project folder, or set the project"))
    if not model_name(context):
        problems.append(("ERROR", "No model name: save the .blend or type a name"))
    problems += checks.check_objects(export_objects(context), schema(), context.evaluated_depsgraph_get())
    return problems


class MealKitProblem(bpy.types.PropertyGroup):
    level: bpy.props.StringProperty()
    text: bpy.props.StringProperty()


class MealKitSceneSettings(bpy.types.PropertyGroup):
    project: bpy.props.StringProperty(name="Project", subtype="DIR_PATH",
                                      description="MealKit project folder (empty: found from the .blend location)")
    model_name: bpy.props.StringProperty(name="Name", description="Path under assets/models without .glb, e.g. props/crate. "
                                         "The first folder sets the kind: characters, props, environment "
                                         "(empty: the .blend name)")
    light_watts: bpy.props.FloatProperty(name="Watts per intensity", default=200.0, min=1.0,
                                         description="Blender point light watts divided by this = engine light intensity "
                                         "(a light's custom property 'intensity' overrides it)")
    scene_name: bpy.props.StringProperty(name="Scene", description="assets/scenes/<name>.scene written by Export Scene "
                                         "(empty: the .blend name)")
    selection_only: bpy.props.BoolProperty(name="Selected only", default=False,
                                           description="Export only the selected objects (otherwise all visible objects)")
    piece_count: bpy.props.IntProperty(name="Pieces", default=16, min=2, max=64, description="How many pieces Cut into Pieces makes of an object")
    piece_seed: bpy.props.IntProperty(name="Seed", default=1, min=0, description="Another number cuts in other places")
    piece_inside: bpy.props.PointerProperty(name="Inside", type=bpy.types.Material, description="Material of the cut faces "
                                            "(empty: the object's first material)")
    problems: bpy.props.CollectionProperty(type=MealKitProblem)
    checked: bpy.props.BoolProperty(default=False)


def store(context, problems):
    settings = context.scene.mealkit
    settings.problems.clear()
    for level, text in problems:
        item = settings.problems.add()
        item.level = level
        item.text = text
    settings.checked = True


class MEALKIT_OT_check(bpy.types.Operator):
    bl_idname = "mealkit.check"
    bl_label = "Check"
    bl_description = "Check the objects against what the MealKit engine supports"

    def execute(self, context):
        problems = run_checks(context)
        store(context, problems)
        for level, text in problems:
            print(f"MealKit {level}: {text}")
        return {"FINISHED"}


class MEALKIT_OT_export(bpy.types.Operator):
    bl_idname = "mealkit.export"
    bl_label = "Export to MealKit"
    bl_description = "Check, then export a .glb into the project's assets/models with the engine's settings"

    def execute(self, context):
        problems = run_checks(context)
        store(context, problems)
        errors = [t for level, t in problems if level == "ERROR"]
        if errors:
            self.report({"ERROR"}, errors[0])
            return {"CANCELLED"}
        path = target_path(context)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        model = schema()["model"]
        # Blender's exporter leaves shape keys out when it applies modifiers (checks.py warns about the ones that stay off then)
        shape_keys = model.get("morphTargets", False) and checks.has_shape_keys(export_objects(context))
        bpy.ops.export_scene.gltf(
            filepath=path,
            export_format="GLB",
            use_selection=context.scene.mealkit.selection_only,
            use_visible=not context.scene.mealkit.selection_only,
            export_apply=not shape_keys,
            export_yup=True,
            export_normals=True,
            export_texcoords=model["material"]["textures"],
            export_tangents=False,
            export_vertex_color="ACTIVE" if model["material"]["vertexColor"] else "NONE",
            export_materials="EXPORT",
            export_image_format="AUTO" if model["material"]["textures"] else "NONE",
            export_animations=model["animation"],
            export_skins=model["skinning"],
            export_morph=shape_keys,
            export_morph_normal=shape_keys,
            export_morph_tangent=False,
            export_cameras=False,
            export_lights=False,
            export_extras=True,
        )
        warnings = sum(1 for level, _ in problems if level == "WARNING")
        message = f"Exported {os.path.relpath(path, project_folder(context))}"
        if warnings:
            message += f" ({warnings} warning(s), see the MealKit panel)"
        self.report({"WARNING"} if warnings else {"INFO"}, message)
        print("MealKit export:", path)
        return {"FINISHED"}


class MEALKIT_OT_cut(bpy.types.Operator):
    bl_idname = "mealkit.cut"
    bl_label = "Cut into Pieces"
    bl_description = ("Make the pieces the active object breaks into, for a breakable object in the game. The object itself stays as it is; "
                      "cutting again replaces the pieces")
    bl_options = {"REGISTER", "UNDO"}

    @classmethod
    def poll(cls, context):
        obj = context.active_object
        return obj is not None and obj.type == "MESH" and not fracture.is_piece(obj)

    def execute(self, context):
        settings = context.scene.mealkit
        obj = context.active_object
        if obj.find_armature() is not None:
            self.report({"ERROR"}, "An object with a skeleton can't break into pieces")
            return {"CANCELLED"}
        most = schema()["model"].get("maxPieces", 64)
        pieces = fracture.cut(obj, min(settings.piece_count, most), settings.piece_seed, settings.piece_inside, context.evaluated_depsgraph_get())
        self.report({"INFO"}, f"'{obj.name}' breaks into {len(pieces)} pieces")
        return {"FINISHED"}


class MEALKIT_OT_export_scene(bpy.types.Operator):
    bl_idname = "mealkit.export_scene"
    bl_label = "Export Scene"
    bl_description = ("Write col_*, obj_*, art_*, scatter_* and terrain_* collections to assets/scenes/<name>.scene. "
                      "Replaces only what the last Blender export wrote; entities added in MkRender stay")

    def execute(self, context):
        project = project_folder(context)
        name = scene_name(context)
        problems = []
        if not project:
            problems.append(("ERROR", "No MealKit project: save the .blend inside a project folder, or set the project"))
        if not name:
            problems.append(("ERROR", "No scene name: save the .blend or type a name"))
        kinds = load_kinds(project) if project else None
        if project and kinds is None:
            problems.append(("ERROR", "build/editor/kinds.txt not found: run the game's <game>_headless --write-kinds or open the editor once"))
        entities = []
        if not problems:
            entities, files, found = scene_export.collect(context.scene, kinds, name, context.scene.mealkit.light_watts)
            problems += found
        store(context, problems)
        errors = [t for level, t in problems if level == "ERROR"]
        if errors:
            self.report({"ERROR"}, errors[0])
            return {"CANCELLED"}
        path, written, replaced = scene_export.write_scene(project, name, entities, files)
        message = f"Exported {written} entities to {os.path.relpath(path, project)} (replaced {replaced} from the last export)"
        warnings = sum(1 for level, _ in problems if level == "WARNING")
        if warnings:
            message += f" ({warnings} warning(s), see the MealKit panel)"
        self.report({"WARNING"} if warnings else {"INFO"}, message)
        print("MealKit scene export:", path)
        return {"FINISHED"}


class MEALKIT_PT_export(bpy.types.Panel):
    bl_label = "MealKit"
    bl_space_type = "VIEW_3D"
    bl_region_type = "UI"
    bl_category = "MealKit"

    def draw(self, context):
        layout = self.layout
        settings = context.scene.mealkit
        project = project_folder(context)
        layout.label(text=f"Project: {project or 'not found'}", icon="FILE_FOLDER" if project else "ERROR")
        layout.prop(settings, "project")
        layout.prop(settings, "model_name", placeholder=model_name(context) or "model")
        layout.prop(settings, "selection_only")
        path = target_path(context)
        if path:
            layout.label(text=os.path.relpath(path, project), icon="EXPORT")
            layout.label(text=f"Kind: {model_kind(model_name(context))['folder']}", icon="INFO")
        row = layout.row()
        row.operator("mealkit.check", icon="CHECKMARK")
        row.operator("mealkit.export", icon="EXPORT")
        layout.separator()
        row = layout.row(align=True)
        row.prop(settings, "piece_count")
        row.prop(settings, "piece_seed")
        layout.prop(settings, "piece_inside")
        layout.operator("mealkit.cut", icon="MOD_EXPLODE")
        layout.separator()
        layout.prop(settings, "scene_name", placeholder=scene_name(context) or "scene")
        layout.prop(settings, "light_watts")
        layout.operator("mealkit.export_scene", icon="SCENE_DATA")
        if settings.checked:
            box = layout.box()
            if not settings.problems:
                box.label(text="Everything is supported", icon="CHECKMARK")
            for p in settings.problems:
                icon = {"ERROR": "ERROR", "WARNING": "INFO"}.get(p.level, "DOT")
                box.label(text=p.text, icon=icon)


def surface_shaders(context):
    """Names of the project's surface shaders (assets/shaders/<name>.surface.hlsl)."""
    project = project_folder(context)
    folder = os.path.join(project, "assets", "shaders") if project else ""
    if not folder or not os.path.isdir(folder):
        return []
    suffix = ".surface.hlsl"
    return sorted(f[:-len(suffix)] for f in os.listdir(folder) if f.endswith(suffix))


# Blender keeps no reference to the strings of a dynamic enum: they are held here
SURFACE_ITEMS = []


def surface_items(self, context):
    SURFACE_ITEMS.clear()
    SURFACE_ITEMS.extend((name, name, "") for name in surface_shaders(context))
    return SURFACE_ITEMS


SURFACE_TYPES = {"float": 1, "float2": 2, "float3": 3, "float4": 4, "color": 3}
SURFACE_TEXTURES = ("texture", "data", "normal")


def surface_params(context, name):
    """[(name, type, default list, (min, max) or None)] from the file's //@param lines. Keep alike with the engine's parser
    (module-render SurfaceParams.cpp), which reports the bad lines: they are skipped here."""
    project = project_folder(context)
    path = os.path.join(project, "assets", "shaders", name + ".surface.hlsl") if project else ""
    params = []
    if not os.path.isfile(path):
        return params
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.strip()
            if not line.startswith("//@param"):
                continue
            words = line[len("//@param"):].replace(",", " ").replace("(", " ").replace(")", " ").split()
            if len(words) >= 2 and words[0] in SURFACE_TEXTURES and words[1].isidentifier():
                params.append((words[1], words[0], words[2] if len(words) > 2 else "", None))
                continue
            if len(words) < 3 or words[0] not in SURFACE_TYPES or not words[1].isidentifier():
                continue
            count = SURFACE_TYPES[words[0]]
            rest = words[2:]
            try:
                default = [float(w) for w in rest[:count]]
                limits = (float(rest[count + 1]), float(rest[count + 2])) if rest[count:count + 1] == ["range"] else None
            except (ValueError, IndexError):
                continue
            if len(default) == count:
                params.append((words[1], words[0], default, limits))
    return params


def add_surface_params(context, material):
    """Creates the custom properties of the parameters the material doesn't have yet, at their defaults."""
    for name, kind, default, limits in surface_params(context, material.get("mealkit_surface", "")):
        key = "mealkit_param_" + name
        if key in material:
            continue
        if kind in SURFACE_TEXTURES:
            material[key] = default  # a path under assets ("" = none)
            continue
        material[key] = default[0] if len(default) == 1 else default
        ui = material.id_properties_ui(key)
        if kind == "color":
            ui.update(subtype="COLOR", min=0.0, soft_max=1.0)
        elif limits:
            ui.update(min=limits[0], max=limits[1])


def surface_report(context, name):
    """Warnings for a shader from the editor's last report (build/editor/surfaces.txt)."""
    project = project_folder(context)
    path = os.path.join(project, "build", "editor", "surfaces.txt") if project else ""
    if not os.path.isfile(path):
        return []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            words = line.split()
            if len(words) == 6 and words[0] == "shader" and words[1] == name:
                try:
                    instructions, instruction_budget, samples, sample_budget = (int(w) for w in words[2:])
                except ValueError:
                    break
                over = []
                if instruction_budget and instructions > instruction_budget:
                    over.append(f"{instructions} instructions (budget {instruction_budget})")
                if sample_budget and samples > sample_budget:
                    over.append(f"{samples} texture samples (budget {sample_budget})")
                return over
    return []


def draw_surface(layout, context, material):
    names = surface_shaders(context)
    name = material.get("mealkit_surface")
    row = layout.row()
    if name is not None:
        row.prop(material, '["mealkit_surface"]', text="Surface shader")
        row.operator("mealkit.feature_remove", text="", icon="X").key = "mealkit_surface"
        if name not in names:
            layout.label(text=f"No assets/shaders/{name}.surface.hlsl in the project", icon="ERROR")
        for warning in surface_report(context, name):
            layout.label(text=warning, icon="ERROR")
        params = surface_params(context, name)
        for param, kind, _, _ in params:
            key = "mealkit_param_" + param
            if key in material:
                line = layout.row(align=True)
                line.prop(material, f'["{key}"]', text=param)
                if kind in SURFACE_TEXTURES:
                    line.operator("mealkit.surface_texture", text="", icon="FILEBROWSER").key = key
        if any("mealkit_param_" + p[0] not in material for p in params):
            layout.operator("mealkit.surface_params", text="Add shader parameters")
        if params:
            layout.operator("mealkit.surface_paste", text="Paste values from Look Dev")
    elif names:
        row.operator_menu_enum("mealkit.surface_set", "shader", text="Add Surface shader")


class MEALKIT_OT_surface_set(bpy.types.Operator):
    bl_idname = "mealkit.surface_set"
    bl_label = "Set MealKit surface shader"
    shader: bpy.props.EnumProperty(name="Shader", items=surface_items)

    def execute(self, context):
        context.material["mealkit_surface"] = self.shader
        add_surface_params(context, context.material)
        return {"FINISHED"}


class MEALKIT_OT_surface_params(bpy.types.Operator):
    bl_idname = "mealkit.surface_params"
    bl_label = "Add MealKit surface shader parameters"

    def execute(self, context):
        add_surface_params(context, context.material)
        return {"FINISHED"}


class MEALKIT_OT_surface_texture(bpy.types.Operator):
    """Picks a texture under the project's assets folder"""
    bl_idname = "mealkit.surface_texture"
    bl_label = "Pick MealKit surface texture"
    key: bpy.props.StringProperty()
    filepath: bpy.props.StringProperty(subtype="FILE_PATH")
    filter_glob: bpy.props.StringProperty(default="*.png;*.jpg;*.jpeg", options={"HIDDEN"})

    def invoke(self, context, event):
        project = project_folder(context)
        if project:
            self.filepath = os.path.join(project, "assets", "textures", "")
        self.material = context.material
        context.window_manager.fileselect_add(self)
        return {"RUNNING_MODAL"}

    def execute(self, context):
        project = project_folder(context)
        material = getattr(self, "material", None) or context.material
        assets = os.path.join(project, "assets") if project else ""
        try:
            relative = os.path.relpath(bpy.path.abspath(self.filepath), assets).replace("\\", "/") if assets else ".."
        except ValueError:  # another drive
            relative = ".."
        if relative.startswith(".."):
            self.report({"ERROR"}, "The texture has to be in the project's assets folder")
            return {"CANCELLED"}
        material[self.key] = relative
        return {"FINISHED"}


class MEALKIT_OT_surface_paste(bpy.types.Operator):
    """Sets the values copied with [Copy values] in the editor's Look Dev"""
    bl_idname = "mealkit.surface_paste"
    bl_label = "Paste MealKit surface values"

    def execute(self, context):
        try:
            values = json.loads(context.window_manager.clipboard)
            items = [(k, v) for k, v in values.items() if k.startswith("mealkit_param_")]
        except (ValueError, AttributeError):
            items = []
        if not items:
            self.report({"ERROR"}, "The clipboard has no surface shader values")
            return {"CANCELLED"}
        add_surface_params(context, context.material)
        for key, value in items:
            context.material[key] = [float(x) for x in value] if isinstance(value, list) else float(value)
        return {"FINISHED"}


class MEALKIT_PT_material(bpy.types.Panel):
    bl_label = "MealKit"
    bl_space_type = "PROPERTIES"
    bl_region_type = "WINDOW"
    bl_context = "material"

    @classmethod
    def poll(cls, context):
        return context.material is not None

    def draw(self, context):
        layout = self.layout
        material = context.material
        features = schema()["materialFeatures"]
        draw_surface(layout, context, material)
        if not features:
            layout.label(text="No engine material features yet: base color and vertex color are used")
            return
        # A custom property "mealkit_<key>" per feature (exported as glTF extras). The schema provides kinds/defaults.
        # The main key (same name as the feature) turns the feature on; dependent keys like colors show only when that feature is on
        for feature in features:
            key = "mealkit_" + feature["key"]
            owner = feature.get("feature", feature["key"])
            if owner != feature["key"] and "mealkit_" + owner not in material:
                continue
            row = layout.row()
            if owner != feature["key"]:
                row.separator(factor=2.0)
            if key in material:
                row.prop(material, f'["{key}"]', text=feature.get("label", feature["key"]))
                row.operator("mealkit.feature_remove", text="", icon="X").key = key
            else:
                op = row.operator("mealkit.feature_add", text="Add " + feature.get("label", feature["key"]))
                op.key = key
                op.value = json.dumps(feature.get("default", 0))
                op.color = bool(feature.get("color", False))
        if any("mealkit_" + f["key"] in material for f in features if f.get("feature") == "wind"):
            layout.label(text="Wind: paint the sway amount into the color attribute alpha (0 = root, 1 = tip)", icon="INFO")


class MEALKIT_OT_feature_add(bpy.types.Operator):
    bl_idname = "mealkit.feature_add"
    bl_label = "Add MealKit feature"
    key: bpy.props.StringProperty()
    value: bpy.props.StringProperty()
    color: bpy.props.BoolProperty()

    def execute(self, context):
        value = json.loads(self.value)
        # Engine values are all floats: so [0, 0, 0] doesn't become an integer array property
        if isinstance(value, list):
            value = [float(v) for v in value]
        elif isinstance(value, (int, float)) and not isinstance(value, bool):
            value = float(value)
        context.material[self.key] = value
        if self.color:  # color picker (linear color, values above 1 are brighter emission)
            context.material.id_properties_ui(self.key).update(subtype="COLOR", min=0.0, soft_max=1.0)
        return {"FINISHED"}


class MEALKIT_OT_feature_remove(bpy.types.Operator):
    bl_idname = "mealkit.feature_remove"
    bl_label = "Remove MealKit feature"
    key: bpy.props.StringProperty()

    def execute(self, context):
        if self.key in context.material:
            del context.material[self.key]
        return {"FINISHED"}


CLASSES = (MealKitProblem, MealKitSceneSettings, MEALKIT_OT_check, MEALKIT_OT_cut, MEALKIT_OT_export, MEALKIT_OT_export_scene, MEALKIT_OT_feature_add,
           MEALKIT_OT_feature_remove, MEALKIT_OT_surface_set, MEALKIT_OT_surface_params, MEALKIT_OT_surface_paste, MEALKIT_OT_surface_texture,
           MEALKIT_PT_export, MEALKIT_PT_material)


def register():
    for c in CLASSES:
        bpy.utils.register_class(c)
    bpy.types.Scene.mealkit = bpy.props.PointerProperty(type=MealKitSceneSettings)


def unregister():
    del bpy.types.Scene.mealkit
    for c in reversed(CLASSES):
        bpy.utils.unregister_class(c)

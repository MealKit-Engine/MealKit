# Pre-export checks: reports what the engine doesn't read (model in schema.json). Results are a list of (level, text).
#   ERROR   not exported
#   WARNING exported but looks different in the engine
#   INFO    for reference (triangle count etc.)

from . import fracture

# If the base color comes from this node, the engine reads it as vertex color (COLOR_0)
VERTEX_COLOR_NODES = {"VERTEX_COLOR", "ATTRIBUTE"}


def _principled(material):
    if not material.node_tree:  # Blender 5.x: materials always have nodes (use_nodes goes away in 6.0)
        return None
    for node in material.node_tree.nodes:
        if node.type == "BSDF_PRINCIPLED":
            return node
    return None


def check_material(material, model):
    out = []
    name = material.name
    tree = material.node_tree
    if tree and not model["material"]["textures"]:
        if any(n.type == "TEX_IMAGE" for n in tree.nodes):
            out.append(("WARNING", f"Material '{name}': image textures are not supported yet (only the base color value)"))
    if tree and model["material"]["textures"]:
        # Images connected outside the texture inputs the engine reads (Principled BSDF inputs exported to glTF) aren't used
        bsdf_inputs = set(model["material"].get("textureInputs", []))
        bsdf = _principled(material)
        for inp in (bsdf.inputs if bsdf is not None else []):
            if inp.is_linked and inp.name not in bsdf_inputs and inp.name not in ("Alpha",) and inp.links[0].from_node.type == "TEX_IMAGE":
                out.append(("WARNING", f"Material '{name}': a texture on '{inp.name}' is not used by the engine"))
    bsdf = _principled(material)
    if tree and bsdf is None:
        out.append(("WARNING", f"Material '{name}': no Principled BSDF, the engine shows it white"))
    elif bsdf is not None:
        base = bsdf.inputs.get("Base Color")
        if base is not None and base.is_linked:
            source = base.links[0].from_node
            if source.type not in VERTEX_COLOR_NODES and source.type != "TEX_IMAGE":  # images/vertex colors are read by the engine
                out.append(("WARNING", f"Material '{name}': base color comes from a '{source.bl_label}' node; "
                                       "the engine uses a color value, an image texture or the vertex color"))
    return out


def has_shape_keys(objects):
    """The basis alone is none."""
    return any(obj.type == "MESH" and obj.data.shape_keys and len(obj.data.shape_keys.key_blocks) > 1 for obj in objects)


def check_cloth(material, objects):
    """mealkit_cloth: the active color attribute's alpha says how far a vertex may swing. Without one the engine pins the top edge."""
    if not material.get("mealkit_cloth", 0):
        return []
    for obj in objects:
        if any(slot.material is material for slot in obj.material_slots) and obj.data.color_attributes.active_color is None:
            return [("INFO", f"Cloth '{material.name}': '{obj.name}' has no color attribute, its top edge is held. "
                             "Paint alpha 0 where it hangs, 1 where it swings freely")]
    return []


def check_objects(objects, schema, depsgraph):
    model = schema["model"]
    out = []
    if not objects:
        return [("ERROR", "Nothing to export: no visible (or selected) mesh objects")]
    materials, armatures = {}, {}
    triangles = targets = moved = 0
    pieces = [obj for obj in objects if fracture.is_piece(obj)]
    whole = [obj for obj in objects if obj not in pieces]
    keys_exported = model.get("morphTargets", False) and has_shape_keys(objects)
    for obj in objects:
        evaluated = obj.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        if mesh is not None:
            mesh.calc_loop_triangles()
            triangles += len(mesh.loop_triangles) if obj in whole or not whole else 0
            if model["material"]["vertexColor"] and len(mesh.color_attributes) > 1:
                out.append(("INFO", f"'{obj.name}': {len(mesh.color_attributes)} color attributes, "
                                    "only the active one is exported"))
            evaluated.to_mesh_clear()
        for slot in obj.material_slots:
            if slot.material:
                materials[slot.material.name] = slot.material
        armature = obj.find_armature()
        if model["skinning"] and armature is not None:
            armatures[armature.name] = armature
        if not model["skinning"] and (armature or any(m.type == "ARMATURE" for m in obj.modifiers)):
            out.append(("WARNING", f"'{obj.name}': skinning is not supported yet, exported in its current pose"))
        if not model["animation"] and obj.animation_data and obj.animation_data.action:
            out.append(("WARNING", f"'{obj.name}': animation is not supported yet and is not exported"))
        if keys_exported:
            left_out = [m.name for m in obj.modifiers if m.type != "ARMATURE" and m.show_viewport]
            if left_out:
                out.append(("WARNING", f"'{obj.name}': with shape keys in the model Blender exports no modifiers, apply first: {', '.join(left_out)}"))
        elif obj.type == "MESH" and obj.data.shape_keys and not model.get("morphTargets", False):
            out.append(("WARNING", f"'{obj.name}': shape keys are not supported, the current shape is exported"))
        if keys_exported and obj.data.shape_keys:
            count = len(obj.data.shape_keys.key_blocks) - 1
            targets += count
            moved += len(obj.data.vertices) if count else 0
    # All armatures together are one skeleton of up to maxJoints joints. Beyond that the engine leaves out the bones that move no vertex, and if
    # that isn't enough it draws the bind pose
    bones = [bone for armature in armatures.values() for bone in armature.data.bones]
    deforming = sum(1 for bone in bones if bone.use_deform)
    most = model.get("maxJoints", 256)
    if deforming > most:
        out.append(("ERROR", f"{', '.join(armatures)}: {deforming} deforming bones, the engine supports {most}"))
    elif len(bones) > most:
        out.append(("WARNING", f"{', '.join(armatures)}: {len(bones)} bones, the engine supports {most}: bones that move no vertex are left out"))
    for material in materials.values():
        out += check_material(material, model)
        out += check_cloth(material, objects)
    if targets > model.get("maxMorphTargets", 256):
        out.append(("WARNING", f"{targets} shape keys, the engine reads {model.get('maxMorphTargets', 256)}"))
    if moved > model.get("maxMovedVertices", 16384):
        out.append(("WARNING", f"{moved} vertices in objects with shape keys, more than about {model.get('maxMovedVertices', 16384)} cost a lot: "
                               "split the face from the body"))
    if pieces:
        # The engine counts the topmost objects with the property: what hangs under one belongs to it
        count = sum(1 for obj in pieces if not fracture.is_piece(obj.parent))
        most = model.get("maxPieces", 64)
        if any(obj.find_armature() for obj in objects):
            out.append(("WARNING", "A model with a skeleton can't break: its pieces are ignored"))
        elif count > most:
            out.append(("WARNING", f"{count} pieces, the engine reads {most}"))
        out.append(("INFO", f"Breaks into {min(count, most)} pieces"))
    if model.get("mergesMeshes"):
        out.append(("INFO", f"{len(whole or objects)} object(s) become one model, {triangles} triangles"))
    return out

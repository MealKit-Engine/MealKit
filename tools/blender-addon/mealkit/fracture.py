# Cuts an object into pieces for models that break (docs/CODING_MODEL.md "Things that break"): Voronoi cells around random points.
# Each piece becomes an object with the custom property mealkit_piece = 1, which the engine reads from the .glb as a piece and not as part of the
# whole model. Cutting by hand works too: give the parts that property. Pieces should be closed and roughly convex, the engine collides their hulls
import random

import bmesh
import bpy
import mathutils

PROPERTY = "mealkit_piece"


def is_piece(obj):
    """The object or one it hangs under has the property (same rule as the engine's import)."""
    while obj is not None:
        if obj.get(PROPERTY, 0):
            return True
        obj = obj.parent
    return False


def cell_points(corners, count, seed):
    """Points spread over the bounding box: of a few random candidates the one farthest from the others, so that pieces are of similar size."""
    lo = [min(c[k] for c in corners) for k in range(3)]
    hi = [max(c[k] for c in corners) for k in range(3)]
    rng = random.Random(seed)

    def candidate():
        return mathutils.Vector([rng.uniform(lo[k], hi[k]) for k in range(3)])

    points = [candidate()]
    while len(points) < count:
        points.append(max((candidate() for _ in range(6)), key=lambda c: min((c - p).length_squared for p in points)))
    return points


def cut(obj, count, seed, inside, depsgraph):
    """The pieces of obj as new objects in the collection "<name> pieces" (made again each time). inside: material of the cut faces or None."""
    evaluated = obj.evaluated_get(depsgraph)
    whole = bpy.data.meshes.new_from_object(evaluated, depsgraph=depsgraph)
    whole.transform(obj.matrix_world)
    if obj.matrix_world.determinant() < 0:
        whole.flip_normals()
    materials = [m for m in whole.materials]
    if inside is not None and inside not in materials:
        materials.append(inside)
    inside_index = materials.index(inside) if inside is not None else 0

    name = obj.name + " pieces"
    collection = bpy.data.collections.get(name)
    if collection is None:
        collection = bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(collection)
    for old in list(collection.objects):
        bpy.data.objects.remove(old)

    points = cell_points([v.co for v in whole.vertices], count, seed)
    pieces = []
    for i, point in enumerate(points):
        bm = bmesh.new()
        bm.from_mesh(whole)
        for other in points:
            if other is point:
                continue
            geometry = bm.verts[:] + bm.edges[:] + bm.faces[:]
            result = bmesh.ops.bisect_plane(bm, geom=geometry, dist=1e-5, plane_co=(point + other) / 2, plane_no=other - point, clear_outer=True)
            edges = [e for e in result["geom_cut"] if isinstance(e, bmesh.types.BMEdge) and e.is_boundary]
            if edges:
                for face in bmesh.ops.holes_fill(bm, edges=edges, sides=0)["faces"]:
                    face.material_index = inside_index
                    face.smooth = False
            if not bm.faces:
                break
        if len(bm.faces) >= 4:
            mesh = bpy.data.meshes.new(f"{obj.name} piece {i + 1}")
            for m in materials:
                mesh.materials.append(m)
            bm.to_mesh(mesh)
            piece = bpy.data.objects.new(mesh.name, mesh)
            piece[PROPERTY] = 1
            piece.display_type = "WIRE"  # they stand inside the whole one
            collection.objects.link(piece)
            pieces.append(piece)
        bm.free()
    bpy.data.meshes.remove(whole)
    return pieces

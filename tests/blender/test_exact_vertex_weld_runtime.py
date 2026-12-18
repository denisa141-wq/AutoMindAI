"""Blender runtime regression test for exact duplicate-vertex welding.

Uses a synthetic triangulated cube with per-face duplicate vertex records.
No user STL/GLB is embedded or modified.
"""
import bpy
import bmesh


def build_triangle_soup_cube():
    # Eight geometric cube corners; each triangle gets its own vertex records.
    corners = [
        (-1.0, -1.0, -1.0), (1.0, -1.0, -1.0),
        (1.0, 1.0, -1.0), (-1.0, 1.0, -1.0),
        (-1.0, -1.0, 1.0), (1.0, -1.0, 1.0),
        (1.0, 1.0, 1.0), (-1.0, 1.0, 1.0),
    ]
    quads = [
        (0, 1, 2, 3), (4, 7, 6, 5),
        (0, 4, 5, 1), (1, 5, 6, 2),
        (2, 6, 7, 3), (4, 0, 3, 7),
    ]
    vertices, faces = [], []
    for quad in quads:
        for tri in ((quad[0], quad[1], quad[2]), (quad[0], quad[2], quad[3])):
            start = len(vertices)
            vertices.extend(corners[index] for index in tri)
            faces.append((start, start + 1, start + 2))
    return vertices, faces


def exact_weld(vertices, faces):
    lookup, unique, remap = {}, [], []
    for coordinate in vertices:
        key = tuple(float(value) for value in coordinate)
        if key not in lookup:
            lookup[key] = len(unique)
            unique.append(key)
        remap.append(lookup[key])
    welded_faces = [tuple(remap[index] for index in face) for face in faces]
    return unique, welded_faces


def main():
    source_vertices, source_faces = build_triangle_soup_cube()
    assert len(source_vertices) == 36
    assert len(source_faces) == 12
    source_snapshot = tuple(tuple(v) for v in source_vertices)

    welded_vertices, welded_faces = exact_weld(source_vertices, source_faces)
    assert len(welded_vertices) == 8
    assert len(welded_faces) == len(source_faces)
    assert tuple(tuple(v) for v in source_vertices) == source_snapshot
    assert max(
        abs(welded_vertices[index][axis] - source_vertices[source_index][axis])
        for source_index, index in enumerate(
            [next(i for i, candidate in enumerate(welded_vertices) if candidate == tuple(source_vertices[j]))
             for j in range(len(source_vertices))]
        )
        for axis in range(3)
    ) == 0.0

    mesh = bpy.data.meshes.new("ExactWeldRegressionMesh")
    mesh.from_pydata(welded_vertices, [], welded_faces)
    mesh.update()
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.edges.ensure_lookup_table()
    bm.verts.ensure_lookup_table()
    assert len(bm.verts) == 8
    assert len(bm.faces) == 12
    assert all(edge.is_manifold for edge in bm.edges)
    assert all(face.is_valid for face in bm.faces)
    components = 0
    unseen = set(bm.verts)
    while unseen:
        components += 1
        stack = [unseen.pop()]
        while stack:
            vertex = stack.pop()
            for edge in vertex.link_edges:
                other = edge.other_vert(vertex)
                if other in unseen:
                    unseen.remove(other)
                    stack.append(other)
    assert components == 1
    bm.free()
    bpy.data.meshes.remove(mesh)
    print("BLENDER_EXACT_WELD_PASS: 36 duplicate records -> 8 exact vertices; 12 faces preserved; closed manifold; 1 component")


if __name__ == "__main__":
    main()

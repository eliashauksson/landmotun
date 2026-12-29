"""Small helpers for models written as Blender scripts. Metres, x right, y forward, z up."""
import bmesh
import bpy
from mathutils import Vector


def material(name, rgb):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.diffuse_color = (*rgb, 1.0)
    return m


def finish(bm, name, materials, smooth_deg=35.0, mirror=False):
    """Welds, optionally mirrors to the left side, turns faces outwards, shades smooth but for sharp edges."""
    if mirror:
        copy = bmesh.ops.duplicate(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:])["geom"]
        for v in (g for g in copy if isinstance(g, bmesh.types.BMVert)):
            v.co.x = -v.co.x
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    for m in materials:
        mesh.materials.append(m)
    mesh.shade_smooth()
    mesh.set_sharp_from_angle(angle=smooth_deg * 3.14159265 / 180.0)
    ob = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(ob)
    return ob


def loft(rings, name, materials, pick=lambda s, k: 0, closed=False, caps=(True, True), **kw):
    """Skin over rings of equally many points; pick(ring, point) gives a face's material."""
    bm = bmesh.new()
    vs = [[bm.verts.new(p) for p in ring] for ring in rings]
    n = len(rings[0])
    for s in range(len(rings) - 1):
        for k in range(n if closed else n - 1):
            j = (k + 1) % n
            f = bm.faces.new((vs[s][k], vs[s][j], vs[s + 1][j], vs[s + 1][k]))
            f.material_index = pick(s, k)
    for ring, cap, s in ((vs[0], caps[0], 0), (vs[-1], caps[1], len(rings) - 2)):
        if cap:
            bm.faces.new(ring).material_index = pick(s, 0)
    return finish(bm, name, materials, **kw)


def tube(a, b, ra, rb, name, mat, sides=10, squash=1.0, mirror=False):
    """A strut or an axle from a to b; squash flattens it across its length."""
    from math import cos, pi, sin
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    u = d.cross(Vector((0, 1, 0)))
    u = (u if u.length > 1e-3 else d.cross(Vector((0, 0, 1)))).normalized()
    v = d.cross(u)
    ring = lambda c, r: [c + r * (squash * cos(2 * pi * k / sides) * u + sin(2 * pi * k / sides) * v)
                         for k in range(sides)]
    return loft([ring(a, ra), ring(b, rb)], name, [mat], closed=True, mirror=mirror)


def lathe(profile, centre, axis, name, materials, sides=20, pick=lambda s, k: 0, **kw):
    """Turns (along, radius) points round an axis: wheels, spinners, trunks."""
    from math import cos, pi, sin
    c, d = Vector(centre), Vector(axis).normalized()
    u = d.orthogonal().normalized()
    v = d.cross(u)
    rings = [[c + a * d + r * (cos(2 * pi * k / sides) * u + sin(2 * pi * k / sides) * v)
              for k in range(sides)] for a, r in profile]
    return loft(rings, name, materials, pick=pick, closed=True, **kw)

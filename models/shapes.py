"""The building blocks of the models: skins over outlines, turned shapes, struts, mirroring.

Metres, x to the right, y forwards, z up, as in the model file (src/core/model.hpp). A script
models/<name>.py has a function build() that makes its objects with these; models/make.py does
the rest. Surfaces are smooth, but for edges sharper than smooth_deg. Every block gives closed
shapes that face outwards.
"""
from math import cos, pi, radians, sin

import bmesh
import bpy
from mathutils import Vector


def paint(name, rgb):
    """A colour of the model, each channel 0 to 1, as the app shows it in full light."""
    material = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    material.diffuse_color = (*rgb, 1.0)
    return material


def finish(bm, name, paints, smooth_deg=35.0, mirror=False):
    """Makes an object of a bmesh. mirror adds its image on the other side of x = 0 and joins
    the two where they touch there."""
    if mirror:
        copy = bmesh.ops.duplicate(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:])["geom"]
        for vert in (g for g in copy if isinstance(g, bmesh.types.BMVert)):
            vert.co.x = -vert.co.x
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    for material in paints:
        mesh.materials.append(material)
    mesh.shade_smooth()
    mesh.set_sharp_from_angle(angle=radians(smooth_deg))
    ob = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(ob)
    return ob


def loft(outlines, name, paints, pick=lambda s, k: 0, closed=False, caps=(True, True), **kw):
    """A skin over outlines of equally many points. pick(outline, point) is the number of the
    paint between them and the next ones. closed joins each outline's last point to its first;
    caps closes the first and the last outline. Without closed the outlines are the right half
    of a shape, from its top to its bottom, and mirror=True has to give the other."""
    bm = bmesh.new()
    verts = [[bm.verts.new(p) for p in outline] for outline in outlines]
    n = len(outlines[0])
    for s in range(len(outlines) - 1):
        for k in range(n if closed else n - 1):
            j = (k + 1) % n
            face = bm.faces.new((verts[s][k], verts[s][j], verts[s + 1][j], verts[s + 1][k]))
            face.material_index = pick(s, k)
    for ring, cap, s in ((verts[0], caps[0], 0), (verts[-1], caps[1], len(outlines) - 2)):
        if cap:
            bm.faces.new(ring).material_index = pick(s, 0)
    return finish(bm, name, paints, **kw)


def lathe(profile, centre, axis, name, paints, sides=20, pick=lambda s, k: 0, **kw):
    """Turns (along the axis, radius) points round an axis: wheels, spinners, trunks. No radius
    may be 0."""
    c, d = Vector(centre), Vector(axis).normalized()
    # Square to x where it can be, so that a shape in the middle is its own mirror image.
    u = d.cross(Vector((1, 0, 0)))
    u = (u if u.length > 1e-3 else d.cross(Vector((0, 1, 0)))).normalized()
    v = d.cross(u)
    rings = [[c + a * d + r * (cos(2 * pi * k / sides) * u + sin(2 * pi * k / sides) * v)
              for k in range(sides)] for a, r in profile]
    return loft(rings, name, paints, pick=pick, closed=True, **kw)


def strut(a, b, radius_a, radius_b, name, material, sides=10, flat=1.0, **kw):
    """A rod from a to b. Below 1, flat is its thickness across y as a share of that along y."""
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    u = d.cross(Vector((0, 1, 0)))
    u = (u if u.length > 1e-3 else Vector((1, 0, 0))).normalized()
    v = d.cross(u)
    ring = lambda c, r: [c + r * (flat * cos(2 * pi * k / sides) * u + sin(2 * pi * k / sides) * v)
                         for k in range(sides)]
    return loft([ring(a, radius_a), ring(b, radius_b)], name, [material], closed=True, **kw)


def turning(objects, part, at, axis):
    """Makes the objects a part of their own, which the app can turn round the axis through at:
    a propeller. What isn't given to a part belongs to "body"."""
    for ob in objects:
        ob["part"] = part
        ob["turns_at"] = tuple(at)
        ob["turns_about"] = tuple(Vector(axis).normalized())

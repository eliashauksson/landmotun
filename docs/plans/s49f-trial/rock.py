"""A boulder, about 2 m wide."""
import random

import bmesh
from mathutils import Vector, noise
from shapes import finish, paint


def build():
    stone = [paint("stone", (.74, .72, .68)), paint("darker", (.67, .65, .61))]
    chance = random.Random(7)
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=3, radius=1.0)
    # Broken faces: whatever is beyond one of these planes is pressed onto it.
    cuts = []
    for _ in range(11):
        way = Vector((chance.gauss(0, 1), chance.gauss(0, 1), chance.gauss(0, .8))).normalized()
        cuts.append((way, chance.uniform(.62, .88)))
    for vert in bm.verts:
        for way, far in cuts:
            over = vert.co.dot(way) - far
            if over > 0:
                vert.co -= over * way
        vert.co += .05 * noise.noise(2.3 * vert.co) * vert.co.normalized()
        vert.co = Vector((1.15 * vert.co.x, .95 * vert.co.y, .75 * vert.co.z + .35))
    for face in bm.faces:
        high = face.calc_center_median()
        face.material_index = int(noise.noise(1.3 * high) > .1)
    finish(bm, "rock", stone, smooth_deg=24)

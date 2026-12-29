"""Draws a model with the app's own light rule (0.25 + 0.75 n.sun, no shadows, no gamma)."""
import sys
from math import cos, radians, sin, tan, pi

import bpy
from mathutils import Vector

HERE = __file__.rsplit("/", 1)[0]
sys.path.insert(0, HERE)
which, out = sys.argv[-2:]
bpy.ops.wm.read_factory_settings(use_empty=True)
if which == "old":
    from shapes import material
    for i, line in enumerate(open(HERE + "/old.txt")  # today's triangles: corners and colour):
        v = [float(x) for x in line.split()]
        me = bpy.data.meshes.new("t")
        me.from_pydata([v[0:3], v[3:6], v[6:9]], [], [(0, 1, 2)])
        me.materials.append(material("%.3f %.3f %.3f" % tuple(v[9:]), v[9:]))
        bpy.context.collection.objects.link(bpy.data.objects.new("t", me))
else:
    import plane
    plane.build()
az, alt = radians(315), radians(45)
az_sun = Vector((sin(az) * cos(alt), cos(az) * cos(alt), sin(alt)))
for m in bpy.data.materials:
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    geo = t.nodes.new("ShaderNodeNewGeometry")
    dot = t.nodes.new("ShaderNodeVectorMath"); dot.operation = "DOT_PRODUCT"
    dot.name = "sun"
    dot.inputs[1].default_value = az_sun
    lit = t.nodes.new("ShaderNodeMath"); lit.operation = "MAXIMUM"; lit.inputs[1].default_value = 0
    k = t.nodes.new("ShaderNodeMath"); k.operation = "MULTIPLY_ADD"
    k.inputs[1].default_value, k.inputs[2].default_value = .75, .25
    e = t.nodes.new("ShaderNodeEmission"); e.inputs[0].default_value = m.diffuse_color
    o = t.nodes.new("ShaderNodeOutputMaterial")
    L = t.links.new
    L(geo.outputs["Normal"], dot.inputs[0]); L(dot.outputs["Value"], lit.inputs[0])
    L(lit.outputs[0], k.inputs[0]); L(k.outputs[0], e.inputs[1]); L(e.outputs[0], o.inputs[0])
s = bpy.context.scene
s.render.engine = "CYCLES"; s.cycles.samples = 24; s.cycles.use_denoising = False
s.view_settings.view_transform = "Raw"
s.world = bpy.data.worlds.new("w"); s.world.use_nodes = True
s.world.node_tree.nodes["Background"].inputs[0].default_value = (.58, .70, .84, 1)
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); s.collection.objects.link(cam); s.camera = cam
cam.data.sensor_fit = "VERTICAL"; cam.data.clip_end = 500
def shot(name, eye, at, fov, w, h):
    cam.location = eye
    cam.rotation_euler = (Vector(at) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
    cam.data.angle = radians(fov)
    s.render.resolution_x, s.render.resolution_y = w, h
    s.render.filepath = f"{out}/{which}-{name}.png"
    bpy.ops.render.render(write_still=True)
shot("front", (-9, 14, 4.5), (0, 0, 0), 25, 1000, 560)
shot("back", (9, -14, 5.5), (0, -.6, 0), 25, 1000, 560)
shot("side", (-22, 0, .5), (0, -.8, 0), 19, 1000, 420)
shot("flight", (0, -52, 7.3), (0, 0, 7.3 * 0), 11.83, 1000, 420)
deps = bpy.context.evaluated_depsgraph_get()
n = 0
for ob in s.objects:
    if ob.type == "MESH":
        ob.data.calc_loop_triangles(); n += len(ob.data.loop_triangles)
print("TRIANGLES", which, n)
if which == "new":
    bpy.ops.wm.save_as_mainfile(filepath=f"{out}/plane.blend")

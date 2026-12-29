import sys, bpy
sys.path.insert(0, __file__.rsplit("/", 1)[0])
bpy.ops.wm.read_factory_settings(use_empty=True)
import plane; plane.build()
with open(sys.argv[1], "w") as f:
    for ob in bpy.context.scene.objects:
        me = ob.data; me.calc_loop_triangles()
        for t in me.loop_triangles:
            c = me.materials[t.material_index].diffuse_color
            for v, n in zip(t.vertices, t.split_normals):
                print(*("%.5f" % x for x in (*me.vertices[v].co, *n, *c[:3])), file=f)

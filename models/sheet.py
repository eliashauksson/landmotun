"""The sheet of pictures by which a model is judged: from the front, the back, the side and
above, and at the size it has in the app. Lit by the app's rule (THE LIGHT, src/core/model.hpp),
without shadows and haze, on the colour of its sky."""
import tempfile
from math import atan, cos, degrees, radians, sin, tan
from pathlib import Path

import bpy
from mathutils import Vector
from PIL import Image, ImageDraw

AMBIENT = 0.25                          # terrain_ambient, src/core/view3d.hpp
SUN = (radians(315.0), radians(45.0))   # azimuth and altitude, src/sim/hillshade.hpp
FOV_DEG = 45.0                          # orbit_fovy_deg, src/core/view3d.hpp
WINDOW_HEIGHT = 800                     # pixels, of the picture at the app's size
SKY = (0.58, 0.70, 0.84)
WIDTH, HEIGHT = 900, 600                # of each picture


def light_as_the_app():
    azimuth, altitude = SUN
    sun = (sin(azimuth) * cos(altitude), cos(azimuth) * cos(altitude), sin(altitude))
    for material in bpy.data.materials:
        material.use_nodes = True
        tree = material.node_tree
        tree.nodes.clear()
        geometry = tree.nodes.new("ShaderNodeNewGeometry")
        dot = tree.nodes.new("ShaderNodeVectorMath")
        dot.operation = "DOT_PRODUCT"
        dot.inputs[1].default_value = sun
        facing = tree.nodes.new("ShaderNodeMath")
        facing.operation = "MAXIMUM"
        facing.inputs[1].default_value = 0.0
        light = tree.nodes.new("ShaderNodeMath")
        light.operation = "MULTIPLY_ADD"
        light.inputs[1].default_value = 1.0 - AMBIENT
        light.inputs[2].default_value = AMBIENT
        glow = tree.nodes.new("ShaderNodeEmission")
        glow.inputs["Color"].default_value = material.diffuse_color
        end = tree.nodes.new("ShaderNodeOutputMaterial")
        tree.links.new(geometry.outputs["Normal"], dot.inputs[0])
        tree.links.new(dot.outputs["Value"], facing.inputs[0])
        tree.links.new(facing.outputs[0], light.inputs[0])
        tree.links.new(light.outputs[0], glow.inputs["Strength"])
        tree.links.new(glow.outputs[0], end.inputs["Surface"])


def draw(objects, seen_from, path):
    light_as_the_app()
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 16
    scene.cycles.use_denoising = False
    scene.view_settings.view_transform = "Raw"  # colours as they are, like the app's
    scene.world = bpy.data.worlds.new("sky")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (*SKY, 1.0)
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.sensor_fit = "VERTICAL"

    corners = [v.co for ob in objects for v in ob.data.vertices]
    low = Vector(min(c[k] for c in corners) for k in range(3))
    high = Vector(max(c[k] for c in corners) for k in range(3))
    middle = 0.5 * (low + high)
    size = (high - low).length

    def shot(eye, at, fov_deg, width, height):
        camera.location = eye
        camera.rotation_euler = (Vector(at) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
        camera.data.angle = radians(fov_deg)
        camera.data.clip_end = 100.0 * size
        scene.render.resolution_x, scene.render.resolution_y = width, height
        with tempfile.TemporaryDirectory() as folder:
            scene.render.filepath = str(Path(folder) / "shot.png")
            bpy.ops.render.render(write_still=True)
            return Image.open(scene.render.filepath).convert("RGB")

    pictures = []
    for name, way in (("front", (-.55, .8, .28)), ("back", (.55, -.8, .35)),
                      ("left side", (-1, 0, .02)), ("above", (0, -.02, 1)),
                      ("below", (.4, .5, -.75))):
        eye = middle + 3.0 * size * Vector(way).normalized()
        pictures.append((name, shot(eye, middle, 13.0, WIDTH, HEIGHT)))
    # As many pixels as in the app's window, then every pixel three times as large.
    eye = Vector(seen_from) if seen_from else middle + size * Vector((0, -4.0, 0.5))
    share = HEIGHT / 3 / WINDOW_HEIGHT
    fov = degrees(2 * atan(share * tan(radians(FOV_DEG) / 2)))
    small = shot(eye, (0, 0, 0) if seen_from else middle, fov, WIDTH // 3, HEIGHT // 3)
    pictures.append((f"as in the app, 3x, from {eye.length:.0f} m",
                     small.resize((WIDTH, HEIGHT), Image.NEAREST)))

    sheet = Image.new("RGB", (3 * WIDTH + 20, 2 * HEIGHT + 10), "white")
    pen = ImageDraw.Draw(sheet)
    for k, (name, picture) in enumerate(pictures):
        at = (k % 3 * (WIDTH + 10), k // 3 * (HEIGHT + 10))
        sheet.paste(picture, at)
        pen.text((at[0] + 14, at[1] + 10), name, fill="black", font_size=26)
    sheet.save(path)

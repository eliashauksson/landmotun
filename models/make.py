"""Makes a model: runs models/<name>.py in Blender and writes

  models/<name>.model         what the app loads (THE MODEL FILE, src/io/model_file.hpp); in git
  out/models/<name>.png       the sheet of pictures (sheet.py)
  out/models/<name>.blend     to look at in Blender. Made anew each time: a change made there is
                              lost, so it belongs in the script

Usage: tools/model.sh <name>, which finds the right Python.
"""
import importlib
import sys
from pathlib import Path

import bpy
from mathutils import Matrix

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.dont_write_bytecode = True


def fnv1a64(data, h=0xCBF29CE484222325):
    """As in src/core/hash.hpp."""
    for byte in data:
        h = (h ^ byte) * 0x100000001B3 % 2**64
    return h


def made_from(name):
    """The hash of the scripts that decide what the file holds, in this order."""
    h = fnv1a64(b"")
    for script in ("make.py", "shapes.py", f"{name}.py"):
        h = fnv1a64((HERE / script).read_bytes(), h)
    return h


def text(values, digits):
    """Numbers with so many digits after the point and no zeros at the end."""
    return " ".join(f"{round(v, digits) + 0.0:.{digits}f}".rstrip("0").rstrip(".") for v in values)


def parts_of(objects):
    """The objects' corners and triangles by part, "body" first. Equal corners are one."""
    parts = {}
    for ob in sorted(objects, key=lambda o: o.get("part", "") != ""):
        turns = "still"
        if "turns_at" in ob:
            turns = "turns " + text([*ob["turns_at"], *ob["turns_about"]], 4)
        _, corners, triangles = parts.setdefault(ob.get("part", "body"), (turns, {}, []))
        if ob.matrix_world != Matrix.Identity(4) or " " in ob.get("part", ""):
            sys.exit(f"{ob.name}: place the corners, not the object, and give its part one word")
        mesh = ob.data
        mesh.calc_loop_triangles()
        for triangle in mesh.loop_triangles:
            colour = mesh.materials[triangle.material_index].diffuse_color[:3]
            numbers = []
            for vertex, normal in zip(triangle.vertices, triangle.split_normals):
                line = " ".join([text(mesh.vertices[vertex].co, 4),
                                 text(normal, 4), text(colour, 3)])
                numbers.append(corners.setdefault(line, len(corners)))
            triangles.append(numbers)
    return parts


def write_model(name, objects, path):
    lines = ["landmotun model 1", f"made from {made_from(name):016x}"]
    count = 0
    for part, (turns, corners, triangles) in parts_of(objects).items():
        lines.append(f"part {part} {len(corners)} {len(triangles)} {turns}")
        lines += corners
        lines += [" ".join(map(str, numbers)) for numbers in triangles]
        count += len(triangles)
    path.write_text("\n".join(lines) + "\nend\n")
    return count


def main():
    name = sys.argv[1]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    model = importlib.import_module(name)
    model.build()
    bpy.context.view_layer.update()
    objects = [ob for ob in bpy.context.scene.objects if ob.type == "MESH"]
    path = HERE / f"{name}.model"
    count = write_model(name, objects, path)
    print(f"{path.relative_to(HERE.parent)}: {count} triangles, "
          f"{path.stat().st_size / 1000:.0f} kB")

    out = HERE.parent / "out" / "models"
    out.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(out / f"{name}.blend"))
    import sheet
    sheet.draw(objects, getattr(model, "SEEN_FROM", None), out / f"{name}.png")
    print(f"out/models/{name}.png and .blend")


main()

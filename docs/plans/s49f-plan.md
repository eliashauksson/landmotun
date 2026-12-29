**Draft, not approved.**

# S49f plan: 3D models from Blender scripts, and a better small plane

Planned 2026-12-29 (Claude Opus 5.6). The user, 2026-12-29: "the 3D model of the plane is all right, but I want something better. [...] I want to take the time now to implement a workflow how we can create 3D models." They chose "Claude writes Blender scripts" the same day.

## Goal

A model is a short Python script that Blender runs without a window. One command turns it into pictures to judge and into a file that the app loads, and the app draws any such file in the light and haze of the land. The first model is a better small plane. The jet (S49e), rocks (S49) and trees (S49b) come the same way later.

## Choices for the user

1. **How far the eye is behind the plane.** Recommended: 30 m instead of 52. From 52 m the plane is 200 pixels wide and a better model shows little; from 30 m it is about 350. It hides a little more of the land, and the horizon sits differently. One number, easy to change after flying.
2. **Smooth edges** (4 samples a pixel) for the whole 3D view. Recommended: yes. Without them the thin struts and wheel legs break up into dots. It also smooths the ridges. It costs frame time on the laptop, which only the laptop can measure; if the limits below don't hold, the samples go down to 2 or the struts get thicker.
3. **The propeller turns** with the motor. Recommended: yes. A propeller that stands still looks wrong now that there is one.
4. **The plane's looks.** White with red, as now, with struts, windows, wheels and a stripe. Shown in pictures before it goes into the app.

## Approach

- **`models/`** holds `shapes.py` (the building blocks: a skin over outlines, a turned shape, a strut, mirroring), one script a model, and the finished files. Blender comes as the Python package `bpy`, pinned at 5.3.1, in a virtual environment of its own (`models/requirements.txt`; 430 MB, Python 3.13). Building and running Landmotun never needs it.
- **`tools/model.sh <name>`** runs the script and writes the model file, a sheet of pictures (front, back, side, and at the size it has in the app) and a `.blend` to look at, the last two into `out/models/`. A change made by hand in Blender is lost at the next run, so it goes into the script.
- **The model file** is a small text format of our own (D13: no glTF library), written out in `src/io/model.hpp`: the triangles by part, each corner with its place, normal and colour, in metres, x right, y forward, z up. It carries a hash of the scripts it was made from, so that a test finds a file that is out of date without needing Blender.
- **`ModelRenderer`** (`src/render/`) replaces `PlaneRenderer`: a model is uploaded once and drawn with a place, axes and a turn for a named part. Light and haze move from the processor to the shader, since thousands of rocks can't be worked out corner by corner each frame. The haze rule goes into one shared shader file that the ground's shader uses too, so there is still one copy in GLSL.
- `core/plane_shape.*` goes. If the jet is built first, its shape is left for this step.
- **A skill `model`** says how a model is made: photos or a description first, the script, the sheet, corrections, then the user's look; how many triangles; how the size on screen decides the detail.

**The trial** (`docs/plans/s49f-trial/`, picture `in-app.jpg`): a plane of 2,932 triangles, against 158 today, was written as a script and drawn in the app itself through a throwaway patch, at 52 m, at 30 m and from close up, with and without smooth edges. The model holds up from close up. In the view of a flight the gain is small without choices 1 and 2. The dark lines of the flaps flicker into dots from behind and go. Drawn by the processor in the cloud, so nothing is known yet about frame times.

## Conventions touched

"Five 3D rules exist twice" and the haze (now one copy in GLSL, one in C++); "a rule added to a 3D shader needs a scene in `--check-shading`"; the depth test's list of what is drawn; "Flying" (the eye's distance). `THIRD_PARTY.md` gets Blender as a tool that isn't linked. No simulation code, config key, snapshot or pinned result changes.

## Tests

- The reader: a hand-written file of two triangles gives those values; a cut-off file, a wrong count and a number that isn't finite are refused with the line.
- The plane's file: 11 m wide and 8.3 m long (S49c's size), the same on both sides, normals of length 1 and on the outer side of their triangle, hash equal to that of the scripts.
- `--check-shading`: a scene with a model, near and far in the haze, against `plane_colour` and `haze_amount` in C++. Seen to fail with the light, the haze and the axes broken.
- The ground's scenes in `--check-shading` stay within their limits after the haze has moved.
- `--smoke`: the flight checks as they are; the propeller turns with the motor and stops at 0 %.

## Done when

- `ctest` passes in `debug`, `release` and `tsan`, and `--smoke` and `--check-shading` pass.
- A second model, a plain rock, goes from script to picture in the app with the skill alone and without a change to C++ (not kept).
- On the laptop at 1024² and 4096²: 95 % of the frames take at most 33 ms in level flight and 42 ms in loops and rolls (S49d's limits), with smooth edges on.
- The user has flown the new plane and likes it.

## Order

Cloud first, on `step/s49f-models`, then the laptop for the flight, the frame times and the finish. Independent of S64, S64a and S65. S49e changes the same few files around the plane, so its flight can be built beside this, and its shape afterwards.

## Out of scope

Placing rocks and trees, many copies of one model, simpler versions for far away, textures, shadows, moving rudders and flaps, the jet's shape, models from AI generators.

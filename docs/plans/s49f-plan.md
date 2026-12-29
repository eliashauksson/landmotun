# S49f plan: 3D models from Blender scripts, and a better small plane

Planned 2026-12-29 (Claude Opus 5.6). The user, 2026-12-29: "the 3D model of the plane is all right, but I want something better. [...] I want to take the time now to implement a workflow how we can create 3D models." They chose "Claude writes Blender scripts" the same day.
Approved by the user: 2026-12-29, "Build it, camera closer", so with the eye at 30 m, smooth edges and a propeller that turns.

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
- **The model file** is a small text format of our own (D13: no glTF library), written out in `src/io/model_file.hpp`: the triangles by part, each corner with its place, normal and colour, in metres, x right, y forward, z up. It carries a hash of the scripts it was made from, so that a test finds a file that is out of date without needing Blender.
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

## Execute notes

- **One sample a pixel where the CPU draws,** so in the cloud and with `--allow-software-renderer`: with four, `--smoke` ran out of its 60 s a check. Smooth edges are therefore checked by eye on the graphics card.
- **Model files hold each corner once,** by its number, which makes the plane's 167 kB instead of about 500.
- **The dark lines of the flaps are gone,** as they flickered.
- **The test of the plane's two sides found a real fault:** the fin was thicker on one side, from a wing's section stood on end.
- **The view from afar in `--check-shading`** first caught neither length of the haze 5 % off. It was made larger and lower until it did.
- **The rock** (`s49f-trial/rock.py`) went from script to picture in the app in two rounds, with no change to C++ but the throwaway line that placed it. It isn't kept.
- `out/` holds nothing that a script can't make again. The pictures of `s49f-trial/built.jpg` came from a throwaway change to `main.cpp`, as in `app-trial.patch`, with four samples.

Each rule was broken once to see its check fail: the light, the haze's lengths and colour, the sea's level, the normals and the turn in the shaders; the place, the bank, the turn and its axis, the propeller's pace and the eye's distance in C++; every refusal of the reader; an old hash, a triangle facing inwards and a corner moved in the plane's file. The propeller's two lines in `--smoke` too.

## Hand-over

**First time.** Everything of the plan is built. All tests, `--smoke` and `--check-shading` pass in the cloud, where the CPU draws. What only the laptop can show: smooth edges on a real graphics card, how smoothly it flies with them, and whether you like it.

The commands below run the two window checks unseen, then the frame times. They need no space and make no world. Best start them when nothing else heavy runs.

```bash run
check() {
    local name=$1
    shift
    if ~/.claude/tools/heavy.sh python3 tools/python/run_hidden.py build/release/bin/landmotun "$@" >"$RESULTS/$name.log" 2>&1; then
        echo "$name: OK"
    else
        echo "$name: FAILED, exit $?"
    fi
}
check smoke --smoke
check shading --check-shading
~/.claude/tools/heavy.sh --timing python3 tools/python/run_beside.py build/release/bin/landmotun --frame-times >"$RESULTS/frame-times.log" 2>&1 && echo "frame times: done" || echo "frame times: FAILED"
```

**What to try.** **Fly** or `F` and a click on the land; a saved world shows more than the new map at the start.

1. **The plane:** shape, colours, struts and wheels. What would you change?
2. **The distance:** the camera is 30 m behind it, not 52. Too close, or does it still leave enough of the land?
3. **Smooth edges:** the struts and the ridges against the sky. Does the picture stutter anywhere, most of all in a loop or a roll?
4. **The propeller** turns with the motor (the arrow keys) and stands at 0 %. Does its pace look right?

`out/models/plane.blend` isn't on the laptop unless you run `tools/model.sh plane` there, which downloads about 450 MB once. You don't need it to fly.

**The user's first flight** (2026-12-29, on `step/s49e-jet`, which has this step in it): "I like the camera". So 30 m stays. The plane's looks, the propeller and how smoothly it flies are still open.

## Finish

**The `reviewer`** (2026-12-29) had eight findings, all of which held up:

1. At 30 pictures a second the propeller seemed to run backwards at full motor (108 degrees a picture, blades alike after 180). Now 7 turns a second instead of 9.
2. With four samples, ground seen edge-on was shaded outside its triangles: blue dots on far slopes. Gone since the land has one sample again (below); the model's shader inputs are `centroid`.
3. `--frame-times` left out the plane in level flight. It is in now, smooth edges and all.
4. "Faces outwards" was tested for a whole part, so a strut turned inside out would have passed. Now for each piece; seen to fail.
5. Nothing tests that the drawn propeller turns: `docs/open-questions.md`.
6. The mirror test compared only places. Now colours and normals too; seen to fail.
7. and 8. Two sentences that were no longer true.

**Frame times on the laptop** (`docs/plans/s49f-results/`): with four samples for the whole 3D view every limit was missed on both maps, up to 77 ms in level flight at 4096² against 33, and with two samples most. With one the times are S49d's within 3 ms. So choice 2 no longer held, and the user chose on 2026-12-29: **"Smooth the plane only"**. `lm::SmoothEdges` draws the plane with four samples in its own part of the picture, over a copy of what is there. The ridges are as they were before this step.

**Codex** had ten findings, all true. Fixed: the main legs and the wing struts began a few centimetres outside the body; the propeller's blades were set for thrust backwards; `make.py` refuses an object that was moved as a whole, and a part's name with a space; the sheet's picture "as in the app" cut off the wing tips; the propeller stands when the line says 0 %; `--check-shading` takes a colour for each corner; the mirror test also compares the skin's area; an included shader file needs no newline at its end. Left: one angle for all turning parts (`docs/open-questions.md`).

New checks, each seen to fail: `--check-shading` draws the model with smooth edges too, alone and behind a nearer one (depth or colour not copied, one sample, part of the picture too small); `shown_box` and `model_radius_m` in `tests/test_model.cpp`.

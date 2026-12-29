---
name: model
description: Makes or changes a 3D model for the app (plane, jet, rock, tree, house) as a Blender script. Use whenever something new is to be seen in the 3D view as an object, or an existing model should look different. Not for the ground, the water or their colours.
---

# How a 3D model is made

A model is a script, `models/<name>.py`, that Blender runs without a window. `tools/model.sh <name>` makes from it `models/<name>.model`, which the app loads, and in `out/models/` a sheet of pictures and a `.blend`. It works in the cloud. The script and the `.model` go into git, nothing else.

## Before the script

1. **What it is like.** Ask for a photo or two, or name the real thing you take as a model, with its true size. Models are in metres.
2. **How large it is on screen.** At the app's 800 pixels of height, a thing of `s` metres seen from `d` metres is about `970 * s / d` pixels high. What is under a pixel is not worth a triangle; what is thinner than two breaks up without a graphics card's smoothing. The outline and the large areas of colour decide how it looks, then the shape of the shadow side, small parts last.
3. **How many triangles.** One of its kind, near the eye: up to about 5,000 (the small plane has 3,000). One of thousands: a few hundred at most, and fewer for those far away.

## The script

- `build()` makes everything from the blocks in `models/shapes.py`: `loft` (a skin over outlines), `lathe` (a turned shape), `strut`, `paint`, `turning` (a part that the app turns). `models/plane.py` is the example. x is to the right, y forwards, z up; the place it is drawn at is 0.
- **Numbers from the real thing,** in tables with a line that says what each column is, so that a change is a change of a number.
- **Anything random has a fixed seed,** or the file differs at each run.
- Shapes are closed. Colours are plain, one for each face: no textures, no gloss, no glass that lets light through. The app lights a model like the ground, without shadows, so the side away from the sun is dark: keep colours lighter than they seem right.
- `SEEN_FROM` is where the app's eye is, if that is fixed.
- A block that is missing goes into `shapes.py` only if a second model will use it. Changing `shapes.py` or `make.py` makes every `.model` out of date: run `tools/model.sh` for each, and look that the others came out as before (`git diff --stat`).

## Looking

Run it, **look at the sheet yourself**, and correct it until nothing is left that you would point out in someone else's. Look for: proportions against the photo; parts that float, or stick out where they shouldn't; hard edges on round things and round ones on hard; whether you still know what it is in "as in the app". Two to four rounds are usual.

Then show the user the sheet. **They decide how it looks.** Changes they make in Blender itself are lost at the next run, so carry them over into the script.

## Into the app

- `lm::read_model` and `lm::ModelRenderer` (`src/render/model_view.hpp`) draw any model; only a new kind of thing needs C++, to say where it stands.
- `ctest` checks of every `.model` that it is up to date, closed and faces outwards. A size that matters gets a test of its own, as in `tests/test_model_file.cpp`.
- Look at it in the app too, in the light of the land: in the cloud `tools/cloud-window.sh`, which draws without smooth edges.

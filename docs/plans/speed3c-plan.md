# Speed step 3c: the app's waits

Approved by the user on 2027-01-01 as part 3c of `speed3-plan.md`, which has the goal, the tests and the targets: no frame over 50 ms for a new picture at 4096² (470 to 620 ms in S65), opening and saving in at most half the time, the same land, peak memory at most 10 % above `main`'s. Here are the execute notes and the hand-over. Built by Claude Opus 5.6 on `step/speed3c`, on top of `main` at 1598077 (3b).

## Execute notes

- **The checksum** (`core/hash.cpp`) takes 16 bytes at once and shares long data between threads, in blocks of 1 MiB whose remainders are then added up. Same values, same file format. In the cloud (4 cores, 4096²) opening a world with its water takes 1.6 s, 3.9 before, and saving it 0.6, 3.9 before.
- **A picture's arrays** for the graphics card (`MapTexels`, `detail/map_texels.*`) are made by the simulation's thread with the picture, and no longer by the window's. That takes the worker 0.26 s at 4096² in the cloud; the window's thread did the same work before, beside the worker's next step.
- **Sending in parts** (SENDING, `render/map_view.hpp`): 16 MiB a frame, so 4096² takes some 27 frames and maps up to about 800² still one. The old map stays on screen, and in the app's state, until the new one is complete. The 2D view's coloured copy is made in parts too, and again if a layer is switched meanwhile.
- **The tiles between the cells** had the same wait (90 to 165 ms by S46d's measurement), so they are sent in parts as well, after the map, into a second set of textures (147 MB more on the card, once a picture has brought tiles) that takes the place of the first with the map.
- **The uplift map** isn't sent again with the pictures of a run, as no step changes it.
- **The app's state meanwhile:** the worker isn't asked for more, and the app counts as not idle, and as busy for a new map. So a new world or a flight waits for the picture as it waits for a step. A save writes the world on screen, as it does while a step is made; it then counts as not saved.
- **New checks:** `--check-shading` compares a map and tiles sent in parts with the same sent whole, byte for byte, and that nothing of them shows before the end (`sending_check.hpp`); `--smoke` sends its small maps over some five frames; `ctest` has the checksum against the rule a bit at a time, every array against its field, and the pictures' arrays. Each was seen to fail with a fault planted: 5 in the checksum, 9 in the arrays, 10 in the sending, 2 in the app.
- **The reviews** (the `reviewer` and Codex, both on 106ae73) found no wrong picture and no wrong world. Mended: a frame in which one picture ends and the next begins sent two shares; the tiles of a picture that failed weren't freed; the whole uplift map was copied for each picture; `--frame-times` counted frames of a picture that was never shown; five sentences in the documents. Three checks are new, each seen to fail: the smallest river changed while a map comes over, another map with the same uplift, and the app busy while a new map arrives.
- **Accepted from the reviews:** where the camera turns while a picture comes over, the new tiles are for where it looked before, so ground is coarser for some frames (`docs/known-limits.md`). Uploads of tiles aren't checked for errors of the graphics card, as before.
- **The check "the pace holds the run"** of `--smoke` failed on the laptop: steps made before the choice reached the screen after it, as pictures now take several frames. It waits for them now. The pace itself was right.
- **A fault that only a fast computer showed,** found by `--smoke` on the laptop after the reviews: with the next picture always ready when one was on screen, the app never let go of a changed uplift or rain that waited, so its mark stayed while playing. Mended; the check now sends its pictures so slowly that it fails in the cloud, too, without the mending.
- **First laptop timing** (f0c398a; on mains, the processor held at 2.35 GHz, a new 4096² map). Opening 4.40 to 1.63 s, reading the file 3.21 to 0.43 and saving 4.81 to 0.64: targets met. The slowest frame of a picture, 790 to 1010 ms before, was 58 to 60 ms, and 117 low over the ground with detail, where the peak memory also rose by 17 %. Two targets missed, hence the next two points.
- **The tiles go over as whole rows of texels** (`detail/tile_texels.*`), which the simulation's thread writes: a third of the memory of the tiles themselves, and one copy for 427 tiles instead of three for each. They share the map's 16 MiB a frame. Its test and the four checks of the sending were each seen to fail with a fault planted.
- **The old map is cleared away on a thread of its own** (`show_map`). In the cloud giving back its memory took 54 to 90 ms at 4096², in the one frame that also shows the new one. Only time depends on it, so no test is for it alone.
- **Where the last slow frames came from** (measured with `speed3c-trial/parts.patch`). Sending 16 MiB took 2 to 3 ms, but 12 to 40 in the first frame of each texture, where the driver clears the new texture's memory, whatever the share of a frame is. So while a world runs, the textures of the map before stay and the next map goes into them (SPARE TEXTURES, `render/map_view.hpp`); a pause gives them back. A check in `--check-shading` sends eleven maps in turn into old textures, with other layers and grids between them, and `--smoke` sees that Play keeps them and Pause doesn't; nine faults planted, each seen. The other half of the slow time was the window's thread waiting for a core, as the simulation uses them all. In the app the simulation's threads now give way to it (GIVING WAY, `core/parallel.hpp`), which cost no steps in the trial. `lmcli` keeps its priority.
- **Second laptop timing** (38ee1fb, the same map and clock). Slowest frame of a picture: 48 ms for the whole map, 42 low over the ground, 53 and 62 with detail; in a second run, with the parts measured, 48, 46, 46 and 80. Of 1000 such frames in the first three cameras none took over 50 ms in that run; of 385 in the last 13 did. There drawing alone takes 31 ms, and is the longest part of every frame over 40, so the rest of this target is part 3d's. Peak memory 7.14 to 7.20 GiB (7.16 before) and 8.06 with detail close up (7.52), at most 7 % more: target met.
- **Small maps** (38ee1fb against 1598077, in turn, medians of three). 1024²: 2 % fewer steps a second in every camera (3.69 to 3.61), slowest frame 61 to 66 ms before and 21 to 37 now, low with detail 277 and 61. 512²: steps between 6 % fewer (whole map with detail, the one case whose slowest frame got longer, 32 to 37 ms) and 7 % more (low with detail, where pictures come 12 % less often and the slowest frame went from 233 to 56 ms). Peak memory at 1024² 0.64 to 0.71 GiB. Why the steps are fewer wasn't looked into.
- **Second review**, of what came after the first (the `reviewer`): a ground colour or river switch changed while a picture's tiles came over left the 2D view's coloured copy old, and a forcing value set back at the wrong moment lost its mark one picture early. Both mended; `show()` now refuses colours that aren't what is drawn. `--smoke` has a check for each, which fail without the mending.
- **Same land:** `speed_compare.py bits` says "same" in all 18 cases.
- **Left alone:** of a new map's 3.8 s, 2.7 are the terrain itself. Saving still runs on the window's thread.

## Hand-over

**Round 1.** The `run` block takes about 35 minutes (guess), most of it building the program from before and two rounds of `--frame-times` on a new map of 4096². The laptop should be on mains and not in heavy use meanwhile.

```bash run
docs/plans/speed3c-trial/measure.sh
```

```bash open
exec build/release/bin/landmotun
```

**What to look at:** make a new map of 4096², play it, and turn the 3D view while it plays. The window should no longer stand still when a new picture comes. Nothing should look different otherwise.

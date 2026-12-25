# The pictures in the top README

Made with the app's own rendering code, driven by a temporary script that is not in git. To retake them by hand:

- **World:** release `lmcli run configs/default.toml --years 500000 --save <file>`, loaded in the app. `map-generated.jpg` is the map before loading.
- **Window:** 1280 x 800 at display scale 1.
- **2D** (`map-generated`, `map-eroded`, `drainage-area`, `overlay-*`): fitted view, water shown, rivers from 1 km2; `drainage-area` and each `overlay-*` use the overlay of that name (`map-eroded` is the rivers overlay). Cropped to x 240..1040.
- **3D** (`hero-3d`, `app-3d`): exaggeration 2.0, azimuth 35, elevation 28 degrees, distance 47 km (about half the fitted one), rivers from 3 km2, the scenic look and detail on (the app's defaults), the panel where it first opens (no saved layout).
- **Valley** (`valley-floor`): 1200 x 750, no panel, the same world; cell (105, 91), azimuth 153, elevation 30 degrees, distance 1.2 km, exaggeration 1, rivers from 1 km2, the accurate look, detail on and settled (every tile there).
- **Capture:** `hero-3d` and the 2D ones with F12 (no panel); `app-3d` with a screen grab of the window. At AF3 all eight there were then were taken by a temporary patch to `main.cpp` (`LM_PICTURES=<snapshot>`: loads it, sets the views above, saves them in turn, exits), kept outside git in `out/readme-af3/pictures.patch`, built in a worktree of its own. S57 retook all eight with the new default. `map-generated.jpg` was unchanged. The new patch, `out/s57/look/pictures.patch` (outside git), also reads the output directory from `LM_PICTURES_OUT`. S58 retook `hero-3d` and `app-3d` with it; the six 2D pictures came out byte for byte the same and stayed. `valley-floor` was drawn offscreen by a temporary change to `--frame-times` (`out/s58/look-camera.patch`, outside git; line "soft" of `out/s58/scripts/cams-look.txt`, with `LM_PICS`, `LM_PICS_WORLD` and `LM_PICS_OUT` set). Check first that the world holds no tower (its highest cell against the 99.9th percentile).
- **Output:** JPEG, quality 90 (Pillow in `tools/.venv`).

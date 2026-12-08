# The pictures in the top README

Made with the app's own rendering code, driven by a temporary script that is not in git. To retake them by hand:

- **World:** release `lmcli run configs/default.toml --years 500000 --save <file>`, loaded in the app. `map-generated.jpg` is the map before loading.
- **Window:** 1280 x 800 at display scale 1.
- **2D** (`map-generated`, `map-eroded`, `drainage-area`, `overlay-*`): fitted view, water shown, rivers from 1 km2; `drainage-area` and each `overlay-*` use the overlay of that name (`map-eroded` is the rivers overlay). Cropped to x 240..1040.
- **3D** (`hero-3d`, `app-3d`): exaggeration 2.0, azimuth 35, elevation 28 degrees, distance about half the fitted one (the panel reads about 47 km; the nearest wheel step is close enough), rivers from 3 km2.
- **Capture:** `hero-3d` and the 2D ones with F12 (no panel); `app-3d` with a screen grab of the window.
- **Output:** JPEG, quality 90 (Pillow in `tools/.venv`).

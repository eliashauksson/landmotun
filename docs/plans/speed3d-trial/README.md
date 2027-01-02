# Trial for speed step 3d, not for merging

- `probe.patch`: prints where a frame's time goes in `--frame-times`.
- `ways.patch` (it holds `probe.patch`; apply it alone): draws every fixed camera in several ways, compares the pictures pixel for pixel, and flies with the way named in `LM_RIVERS`. `LM_FRAMES` is the frames a way and a turn, `LM_POSE` one camera alone.
- `ways.py <output>` sums it up.

Ways: 0 as it is; 1 a river cell's area is looked up before its link; 2 as 1, and blocks of 4 x 4 cells without a river are skipped; 3 the same with blocks of 2 x 2; 4 as 3, patches drawn near to far; 5 as 3, triangles seen from below left out; 6 as 3, without the clip planes of the map's edges; 7 as 3, each patch in strips of 8 quads; 9 no rivers.

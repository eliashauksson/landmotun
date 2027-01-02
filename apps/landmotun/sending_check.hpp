// Part of `landmotun --check-shading`: a map sent in parts (SENDING, render/map_view.hpp) and
// the tiles of a filled cache (TerrainRenderer::send). Until the new map is shown, every picture
// must stay that of the old one, and then it must be that of the same map sent whole, byte for
// byte: in 2D in every ground colour and zoomed out, from the coloured copy, and in 3D.
#pragma once

// Prints what it found and returns whether all pictures were as they must be.
bool check_sending();

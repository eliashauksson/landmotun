// The planes to choose from before a flight: a card for each beside "Fly" (view_group.hpp), with
// its picture, its name and how fast it starts. The one that will be flown is lit; a click on a
// card changes it, and so do the keys 1 and 2 (view_input.hpp).
#pragma once

struct ControlsState;
struct PlaneModels;
struct ViewState;
class Pictures;

// Nothing unless a start is chosen or waited for. Recorded as "planes", the cards as
// "planes/small plane" and "planes/jet". Call it after view_group.
void plane_choice(ControlsState& state, ViewState& views, const PlaneModels& planes,
                  Pictures& pictures);

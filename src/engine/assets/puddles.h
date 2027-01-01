// Where there is a puddle over the ground of a map, only for the sound of the steps.
#pragma once
#include "engine/assets/map_file.h"

// Only the pieces of water the game puts over the ground, and only where their image shows water: each is a rectangle, clear outside the
// drawing. The rest of the ground sounds like what the files say it is, even where water is painted on it.
World findPuddles(const MapCpu& map);

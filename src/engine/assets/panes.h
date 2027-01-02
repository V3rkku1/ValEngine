// The glass of a map one sees through: bullets and people still find it, and the sight goes on.
#pragma once
#include "engine/assets/map_file.h"

// The translucent sections with a surface of glass. Glass painted on a wall is opaque in the files, and stays a wall.
std::vector<Pane> findPanes(const MapCpu& map);

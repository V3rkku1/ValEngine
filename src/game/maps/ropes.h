// The ropes one climbs. The files read from the game do not say which pieces they are: they are found by the name and the shape of
// what is drawn, so a map read before has them too.
#pragma once
#include "engine/assets/map_file.h"
#include "game/player/movement.h"
#include <string>
#include <vector>

// seen: a line for each long and thin thing of the map, to find out the name of a rope that was missed
std::vector<Rope> findRopes(const MapCpu& map, std::string* seen = nullptr);
int ropeAtHand(const std::vector<Rope>& ropes, const Player& p, const World& world);  // -1: none

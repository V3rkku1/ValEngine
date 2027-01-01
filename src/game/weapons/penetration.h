// Bullets through walls: what each material takes from the bullet, by its thickness, and the damage left after it. The numbers of
// the surfaces, of the weapons and the damage curve are read from the game (Impacts.fx).
#pragma once
#include "engine/physics/collision.h"
#include <utility>
#include <vector>

struct WallRules {
    std::vector<float> resists;  // by surface: how much of the energy each unit of thickness spends
    std::vector<std::pair<float, float>> left;  // energy spent, 0 to 100 -> part of the damage left
};

struct BulletForce {
    float range = 1;  // how much farther than a common bullet it goes in the same material
    float strength = 1;  // multiplies the damage left, which never passes the full one
};

// One face that a bullet crossed, or where it stopped.
struct Touch {
    enum Kind { First, FirstStops, Next, NextStops, Exit };  // the first wall, any other after it, and the way out of any
    Kind kind = First;
    float dist = 0;
    Vec3 n;  // against the bullet, or along it on an exit
    int surface = 0;
    int part = -1;  // see RayHit
};

struct BulletPath {
    std::vector<Touch> touches;
    float until = 0;  // where it stops, or the whole range
    std::vector<std::pair<float, float>> after;  // from this distance on, the part of the damage left
    float left(float dist) const;
};

// Without rules, or in a wall of an unknown surface, the first wall stops the bullet.
BulletPath crossWalls(const World& world, const Vec3& from, const Vec3& dir, float range, const WallRules& rules, const BulletForce& force);

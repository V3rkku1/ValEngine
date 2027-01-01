// Constants and helpers shared by the weapon_*.cpp files.
#pragma once
#include "game/weapons/weapon.h"
#include "engine/assets/data_names.h"
#include <algorithm>
#include <cmath>

// Weapon field of view: 70 degrees horizontal at 16:9. The 82.4 in the files (EquippableGroupControlFOV) is not the angle it is
// shown with on screen:
// with it the stock and the arm enter the image, and the game crops them. The eye stays still in arms space, at the height of the
// Camera bone of the idle pose.
namespace weapon_detail {
    // splice: the game's StopAnimBlendOutTime; using the same time for every interrupted action is our choice
    constexpr float kWeaponFov = 70, kArmsEye = 167.35f, kSplice = .125f;

    // How the hand socket (R_WeaponPointSocket) is turned over its bone, the same for every weapon. The model itself may rest
    // turned another way (the knife of Champions 2026): it is its animation that puts it in place.
    inline Matrix inSocket() { return matrix({{.5f, -.5f, .5f, .5f}, {}, {1, 1, 1}}); }

    // While aiming, the file's Fov1P times a correction applies, with the aim point at the distance the weapon declares
    // (AdsForwardOffset). The correction is a reference measurement: three rifles and the
    // Sheriff have their own value, the rest use cos2(Fov1P / 2).
    inline float aimingFov(const std::string& weapon, float fov1P) {
        const float m = fov1P * .00872664626f, c = std::cos(m), k = weapon == "Vandal" || weapon == "Sheriff" ? .75f
            : weapon == "Phantom" ? .774f : weapon == "Guardian" ? .955f : c * c;
        return 2 * std::atan(std::tan(m) * k) * 57.2957795f;
    }
}

// Assumption: opening of the Bucky burst, which was not found in the files
namespace weapon_detail { constexpr float kRad = .0174532925f, kExplosion = 3.5f; }

// Program that puts a game drawing in the middle of the screen. Each drawing expects its data in its own order, so the program is
// assembled for it.
inline Vec3 normalize(Vec3 v) {
    const float n = std::sqrt(dot(v, v));
    return n > 1e-6f ? v * (1 / n) : Vec3{ 0, 0, 1 };
}

using namespace weapon_detail;

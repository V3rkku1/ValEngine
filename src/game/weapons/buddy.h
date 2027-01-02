// Gun buddies: what hangs from a weapon. buddies/list.txt has all of them and buddies/<level>.buddy the model of one (formats in
// tools/extractor/Weapons/Weapon.Buddies.cs).
#pragma once
#include "game/weapons/hands.h"

struct Buddy {
    static constexpr const char* kVersion = "TRG1";
    Hands look;  // only the materials
    struct Piece {
        Model model;
        Bone at;
    };
    std::vector<Piece> pieces;
    Vec3 middle;  // of all of them, from where it hangs
};

struct BuddyName { std::string name, level; };

std::vector<BuddyName> loadBuddies(const std::filesystem::path& data);
std::filesystem::path buddyFile(const std::filesystem::path& data, const std::string& level);
std::shared_ptr<const Buddy> readBuddy(ID3D11Device* d, const std::filesystem::path& file);  // throws when it cannot be read

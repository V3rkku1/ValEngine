// How the textures of the game are read: by whatever draws a material of the game.
#pragma once
#include <d3d11.h>

// Anisotropic even on Low: the menu of VALORANT has this apart from the quality of the textures. Without it, a surface seen at an angle
// reads a small mip, where the neighboring pieces of the texture run into each other: dark grooves turn wide and pale. Checked against a
// picture of the game: each level comes closer to it, up to this one.
inline void filterAsGame(D3D11_SAMPLER_DESC& s) {
    s.Filter = D3D11_FILTER_ANISOTROPIC;
    s.MaxAnisotropy = 16;
}

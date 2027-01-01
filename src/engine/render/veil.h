// A round wall of light, seen from both sides: the barrier before a round, and what rises where the last one of it died.
// shortcut: its look is ours; draw the meshes and the particles of the game when the extractor reads them.
#pragma once
#include "engine/render/renderer.h"

class Veil {
public:
    struct Ring {
        Vec3 bottom;  // its center
        float radius = 0, height = 0;
        float color[3]{};
        float strength = 1;  // 0: not seen
        float streaks = 0;  // 0 the grid of a barrier, 1 light that rises
    };
    bool init(ID3D11Device* d, std::string& error);
    void draw(ID3D11DeviceContext* x, float aspect, const Camera& cam, const Ring& ring, float time);  // behind what is already drawn in front
private:
    template <class T> using P = Microsoft::WRL::ComPtr<T>;
    P<ID3D11VertexShader> vs_;
    P<ID3D11PixelShader> ps_;
    P<ID3D11Buffer> cb_;
    P<ID3D11BlendState> bl_;
    P<ID3D11DepthStencilState> ds_;
    P<ID3D11RasterizerState> rs_;
    bool ok_ = false;
};

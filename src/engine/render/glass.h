#pragma once
#include "engine/render/renderer.h"

// A box of clear glass. joints: distance between the lines where its sheets meet, 0 for a single sheet; milk: how much white it has.
struct GlassBox {
    Box box;
    float joints = 0, milk = 0;
};

// Glass over a scene already drawn: it reflects what is on the screen, taken as very far away, so it is meant for a sky.
class Glass {
public:
    bool init(ID3D11Device* dev, std::vector<GlassBox> boxes, std::string& error);
    void draw(Renderer& v, const Camera& cam, const Vec3& sun);  // in the order of the list: the farthest first
private:
    template <class T> using P = Microsoft::WRL::ComPtr<T>;
    std::vector<GlassBox> boxes_;
    P<ID3D11VertexShader> vs_;
    P<ID3D11PixelShader> ps_;
    P<ID3D11Buffer> cb_;
    P<ID3D11SamplerState> sa_;
    P<ID3D11BlendState> bl_;
    P<ID3D11DepthStencilState> ds_;
    P<ID3D11RasterizerState> rs_;
    bool ok_ = false;
};

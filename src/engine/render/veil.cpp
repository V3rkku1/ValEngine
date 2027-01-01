#include "engine/render/veil.h"
#include "engine/render/shader.h"
#include <cstring>
#include <d3dcompiler.h>

static const char kVeilShader[] = R"(
cbuffer C : register(b0) {
    row_major float4x4 vp;
    float4 bottom;  // w: radius
    float4 color;  // w: strength
    float4 how;  // height, time, streaks
};
struct V { float4 p : SV_Position; float2 at : A; };  // at: cm around it, and up

V vs(uint i : SV_VertexID) {
    static const float2 corner[6] = {float2(0, 0), float2(1, 0), float2(0, 1), float2(0, 1), float2(1, 0), float2(1, 1)};
    float2 c = corner[i % 6];
    float a = (i / 6 + c.x) * 6.2831853 / 64;
    V o;
    o.at = float2(a * bottom.w, c.y * how.x);
    o.p = mul(vp, float4(bottom.xyz + float3(cos(a) * bottom.w, sin(a) * bottom.w, o.at.y), 1));
    return o;
}

float4 ps(V i) : SV_Target {
    float around = i.at.x / (6.2831853 * bottom.w), up = i.at.y / how.x, t = how.y;
    // whole numbers around it, for the pattern to meet where the circle closes
    float2 cell = abs(frac(float2(around * round(6.2831853 * bottom.w / 50), i.at.y / 50)) - .5);
    float lines = smoothstep(.46, .5, max(cell.x, cell.y));
    float wave = .5 + .5 * sin(i.at.y * .03 - t * 3 + around * 6.2831853 * 3);
    float edge = exp(-i.at.y / 10);
    float grid = (1 - up) * (.1 + .3 * lines + .12 * wave) + .7 * edge;
    float s = around * 6.2831853;
    float streak = pow(.5 + .5 * sin(s * 17 + sin(s * 5) * 2), 3) * (.55 + .45 * sin(i.at.y * .02 - t * 9 + s * 4));
    float rises = (1 - up) * (1 - up) * (.2 + .8 * streak) + .6 * edge;
    float a = saturate(lerp(grid, rises, how.z)) * color.w;
    return float4(color.rgb * a * (1 + how.z), a * .5);
}
)";

namespace {
    struct Constants { float vp[16], bottom[4], color[4], how[4]; };
}

bool Veil::init(ID3D11Device* d, std::string& error) {
    P<ID3DBlob> v, p, e;
    const auto right = [&](HRESULT hr) {
        if (FAILED(hr) && error.empty()) error = e ? static_cast<const char*>(e->GetBufferPointer()) : "Direct3D refused a resource of the barrier";
        return SUCCEEDED(hr);
    };
    if (!right(compileShader(kVeilShader, sizeof kVeilShader - 1, "vs", "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, &v, &e))) return false;
    e.Reset();
    if (!right(compileShader(kVeilShader, sizeof kVeilShader - 1, "ps", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, &p, &e))) return false;
    e.Reset();
    const CD3D11_BUFFER_DESC bc(sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE);
    CD3D11_DEPTH_STENCIL_DESC zd(D3D11_DEFAULT);
    zd.DepthFunc = D3D11_COMPARISON_GREATER;
    zd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    CD3D11_RASTERIZER_DESC rd(D3D11_DEFAULT);
    rd.CullMode = D3D11_CULL_NONE;
    CD3D11_BLEND_DESC bd(D3D11_DEFAULT);
    auto& r = bd.RenderTarget[0];
    r.BlendEnable = TRUE;
    r.SrcBlend = D3D11_BLEND_ONE;
    r.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    r.SrcBlendAlpha = D3D11_BLEND_ZERO;
    r.DestBlendAlpha = D3D11_BLEND_ONE;
    return ok_ = right(d->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs_))
        && right(d->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps_)) && right(d->CreateBuffer(&bc, nullptr, &cb_))
        && right(d->CreateDepthStencilState(&zd, &ds_)) && right(d->CreateRasterizerState(&rd, &rs_)) && right(d->CreateBlendState(&bd, &bl_));
}

void Veil::draw(ID3D11DeviceContext* x, float aspect, const Camera& cam, const Ring& ring, float time) {
    if (!ok_ || ring.strength <= 0) return;
    Constants c{{}, {ring.bottom.x, ring.bottom.y, ring.bottom.z, ring.radius}, {ring.color[0], ring.color[1], ring.color[2], ring.strength},
        {ring.height, time, ring.streaks, 0}};
    cameraMatrix(cam, aspect, c.vp);
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(x->Map(cb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    std::memcpy(m.pData, &c, sizeof c);
    x->Unmap(cb_.Get(), 0);
    x->IASetInputLayout(nullptr);
    x->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    x->VSSetShader(vs_.Get(), nullptr, 0);
    x->PSSetShader(ps_.Get(), nullptr, 0);
    x->VSSetConstantBuffers(0, 1, cb_.GetAddressOf());
    x->PSSetConstantBuffers(0, 1, cb_.GetAddressOf());
    x->RSSetState(rs_.Get());
    x->OMSetDepthStencilState(ds_.Get(), 0);
    x->OMSetBlendState(bl_.Get(), nullptr, ~0u);
    x->Draw(64 * 6, 0);
    x->OMSetBlendState(nullptr, nullptr, ~0u);
}

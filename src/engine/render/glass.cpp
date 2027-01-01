#include "engine/render/glass.h"
#include "engine/render/glass_shader.h"
#include "engine/render/shader.h"
#include <cstring>
#include <d3dcompiler.h>

namespace {
    struct Constants { float vp[16], eye[4], sun[4], lo[4], hi[4]; };
}

bool Glass::init(ID3D11Device* dev, std::vector<GlassBox> boxes, std::string& error) {
    boxes_ = std::move(boxes);
    P<ID3DBlob> v, p, e;
    error.clear();
    auto right = [&](HRESULT hr) {
        if (FAILED(hr) && error.empty())
            error = e ? static_cast<const char*>(e->GetBufferPointer()) : "Direct3D refused a glass resource";
        return SUCCEEDED(hr);
    };
    auto compile = [&](const char* entry, const char* model, P<ID3DBlob>& out) {
        e.Reset();
        return right(compileShader(kGlassShader, sizeof kGlassShader - 1, entry, model, D3DCOMPILE_OPTIMIZATION_LEVEL3, &out, &e));
    };
    if (!compile("vs", "vs_5_0", v) || !compile("ps", "ps_5_0", p)) return false;
    e.Reset();
    const CD3D11_BUFFER_DESC bc(sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE);
    const CD3D11_SAMPLER_DESC sd(D3D11_DEFAULT);
    CD3D11_DEPTH_STENCIL_DESC zd(D3D11_DEFAULT);
    zd.DepthFunc = D3D11_COMPARISON_GREATER;
    CD3D11_RASTERIZER_DESC rd(D3D11_DEFAULT);
    rd.CullMode = D3D11_CULL_NONE;
    CD3D11_BLEND_DESC bd(D3D11_DEFAULT);
    auto& r = bd.RenderTarget[0];
    r.BlendEnable = TRUE;
    r.SrcBlend = D3D11_BLEND_ONE;
    r.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    return ok_ = right(dev->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs_))
        && right(dev->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps_))
        && right(dev->CreateBuffer(&bc, nullptr, &cb_)) && right(dev->CreateSamplerState(&sd, &sa_))
        && right(dev->CreateDepthStencilState(&zd, &ds_)) && right(dev->CreateRasterizerState(&rd, &rs_))
        && right(dev->CreateBlendState(&bd, &bl_));
}

void Glass::draw(Renderer& v, const Camera& cam, const Vec3& sun) {
    if (!ok_) return;
    ID3D11DeviceContext* x = v.ctx();
    ID3D11ShaderResourceView* scene = v.copyScene();
    Constants c{};
    cameraMatrix(cam, v.aspect(), c.vp);
    std::memcpy(c.eye, &cam.eye, 12);
    std::memcpy(c.sun, &sun, 12);
    x->IASetInputLayout(nullptr);
    x->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    x->VSSetShader(vs_.Get(), nullptr, 0);
    x->PSSetShader(ps_.Get(), nullptr, 0);
    x->VSSetConstantBuffers(0, 1, cb_.GetAddressOf());
    x->PSSetConstantBuffers(0, 1, cb_.GetAddressOf());
    x->PSSetShaderResources(0, 1, &scene);
    x->PSSetSamplers(0, 1, sa_.GetAddressOf());
    x->RSSetState(rs_.Get());
    x->OMSetDepthStencilState(ds_.Get(), 0);
    x->OMSetBlendState(bl_.Get(), nullptr, ~0u);
    for (const GlassBox& b : boxes_) {
        std::memcpy(c.lo, &b.box.min, 12);
        std::memcpy(c.hi, &b.box.max, 12);
        c.lo[3] = b.joints;
        c.hi[3] = b.milk;
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(x->Map(cb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) break;
        std::memcpy(m.pData, &c, sizeof c);
        x->Unmap(cb_.Get(), 0);
        x->Draw(36, 0);
    }
    ID3D11ShaderResourceView* nothing = nullptr;
    x->PSSetShaderResources(0, 1, &nothing);
    x->OMSetBlendState(nullptr, nullptr, ~0u);
}

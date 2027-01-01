// The barrier of the matches, drawn without a window or a video card: seen from inside it, and not with the back to it.
// veil_tests [output.bmp]
#include "engine/render/veil.h"
#include "engine/render/model.h"
#include <cstdio>
#include <fstream>

int main(int n, char** a) {
    constexpr UINT W = 1280, H = 720;
    P<ID3D11Device> d;
    P<ID3D11DeviceContext> x;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, nullptr, &x))) return std::printf("FAIL no Direct3D\n"), 1;
    Veil veil;
    std::string error;
    if (!veil.init(d.Get(), error)) return std::printf("FAIL %s\n", error.c_str()), 1;
    CD3D11_TEXTURE2D_DESC q(DXGI_FORMAT_B8G8R8A8_UNORM, W, H, 1, 1, D3D11_BIND_RENDER_TARGET);
    P<ID3D11Texture2D> t, c;
    P<ID3D11RenderTargetView> v;
    if (FAILED(d->CreateTexture2D(&q, nullptr, &t)) || FAILED(d->CreateRenderTargetView(t.Get(), nullptr, &v))) return 1;
    q.BindFlags = 0, q.Usage = D3D11_USAGE_STAGING, q.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(d->CreateTexture2D(&q, nullptr, &c))) return 1;
    int bad = 0;
    const auto seen = [&](const char* name, const Camera& cam, std::initializer_list<Veil::Ring> rings, bool expected) {
        const float gray[4]{.2f, .2f, .2f, 1};
        x->ClearRenderTargetView(v.Get(), gray);
        x->OMSetRenderTargets(1, v.GetAddressOf(), nullptr);
        const D3D11_VIEWPORT vp{0, 0, W, H, 0, 1};
        x->RSSetViewports(1, &vp);
        for (const Veil::Ring& r : rings) veil.draw(x.Get(), float(W) / H, cam, r, 1);
        x->CopyResource(c.Get(), t.Get());
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(x->Map(c.Get(), 0, D3D11_MAP_READ, 0, &m))) return;
        int changed = 0;
        for (UINT y = 0; y < H; y++)
            for (UINT i = 0; i < W; i++) changed += static_cast<unsigned char*>(m.pData)[y * m.RowPitch + i * 4 + 1] != 51;
        if (n > 1 && expected) {
            BITMAPFILEHEADER f{0x4d42, 54 + W * H * 4, 0, 0, 54};
            BITMAPINFOHEADER b{40, LONG(W), -LONG(H), 1, 32, BI_RGB, 0, 0, 0, 0, 0};
            std::ofstream o(a[1], std::ios::binary);
            o.write(reinterpret_cast<char*>(&f), 14).write(reinterpret_cast<char*>(&b), 40);
            for (UINT y = 0; y < H; y++) o.write(static_cast<char*>(m.pData) + y * m.RowPitch, W * 4);
        }
        x->Unmap(c.Get(), 0);
        const bool ok = expected ? changed > 10000 : !changed;
        std::printf("%s %s: %d pixels\n", ok ? "ok  " : "FAIL", name, changed);
        bad += !ok;
    };
    const Veil::Ring barrier{{0, 0, -100}, 300, 520, {.2f, .85f, .8f}, 1, 0};
    seen("from inside", {{0, 0, 175}}, {barrier}, true);
    seen("with the back to it", {{400, 0, 175}}, {barrier}, false);
    seen("when it is gone", {{0, 0, 175}}, {{{0, 0, 0}, 300, 520, {1, 1, 1}, 0, 0}}, false);
    seen("where one died", {{-600, 0, 175}}, {{{0, 0, 0}, 70, 700, {1, .7f, .25f}, 1, 1}, {{0, 0, 0}, 200, 50, {1, .7f, .25f}, .6f, 1}}, true);
    return bad != 0;
}

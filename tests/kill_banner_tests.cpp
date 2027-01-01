// Kill banners, without a window: checks that every banner in the list opens and draws something, and saves image sheets to look
// at.
// banner_tests <banners folder> [output.bmp] [part of the name or "all"] [kills] [head 0|1] [instants...]
#include "game/ui/kill_banner.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
int main(int n, char** a) {
    if (n < 2) return std::printf("no files read from the game: nothing to check\n"), 0;
    const std::filesystem::path folder = a[1];
    if (!std::filesystem::exists(folder / L"list.txt")) return std::printf("no files read from the game: nothing to check\n"), 0;
    P<ID3D11Device> d;
    P<ID3D11DeviceContext> x;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, nullptr, &x)))
        return 1;
    KillBanner av;
    std::string e;
    {
        size_t z = 0;
        char b[4]{};
        getenv_s(&z, b, "NO_SKULL");
        av.skull(b[0] != '1');
    }
    if (!av.init(d.Get(), folder, e)) return std::printf("FAIL %s\n", e.c_str()), 1;
    Sound sound;
    const std::string only = n > 3 ? a[3] : "all";
    const int kills = n > 4 ? std::atoi(a[4]) : 0;
    const bool head = n > 5 && a[5][0] == '1';
    std::vector<double> ts;
    for (int i = 6; i < n; i++) ts.push_back(std::atof(a[i]));
    if (ts.empty()) ts = {.9};
    std::set<std::string> seen;
    std::vector<std::pair<std::string, std::string>> colors;
    {
        std::ifstream f((folder / L"list.txt").c_str());
        for (std::string l; std::getline(f, l);) {
            const size_t t = l.find('\t'), u = l.find('\t', t + 1);
            std::string k = l.substr(u + 1);
            if (!seen.insert(k).second) continue;
            const std::string color = l.substr(l.rfind('/', t) + 1, t - l.rfind('/', t) - 1);
            if (only == "all" || k.find(only) != k.npos) colors.push_back({color, k});
        }
    }
    // Each frame: the middle part of the 1080-line screen around the banner.
    constexpr UINT L = 1920, A = 1080, Q = 460;
    const UINT views = kills ? 1 : 6, perRow = UINT(std::max<size_t>(views * ts.size(), only == "all" ? 12 : views * ts.size())),
        lines = UINT((colors.size() * views * ts.size() + perRow - 1) / perRow);
    const bool saves = n > 2 && std::string(a[2]) != "-";
    const CD3D11_TEXTURE2D_DESC q(DXGI_FORMAT_R8G8B8A8_UNORM, L, A, 1, 1, D3D11_BIND_RENDER_TARGET);
    P<ID3D11Texture2D> t, c;
    P<ID3D11RenderTargetView> v;
    if (FAILED(d->CreateTexture2D(&q, nullptr, &t)) || FAILED(d->CreateRenderTargetView(t.Get(), nullptr, &v)))
        return 1;
    auto qc = q;
    qc.BindFlags = 0;
    qc.Usage = D3D11_USAGE_STAGING;
    qc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(d->CreateTexture2D(&qc, nullptr, &c))) return 1;
    const UINT W = perRow * Q / 2, H = lines * Q / 2;
    std::vector<unsigned char> img(saves ? size_t(W) * H * 3 : 0);
    size_t k = 0;
    int bad = 0;
    // a kill right before another weapon comes to the hand keeps the banner of its own
    for (const auto& [color, name] : colors) {
        if (name.find("KillBannerData_Base") != name.npos) continue;
        av.prepare(color);
        av.show(sound, 1, false, 0, 100);
        av.prepare("");
        for (int i = 0; i < 5000 && av.inUse().empty(); i++, Sleep(1)) av.draw(x.Get(), float(L), float(A), 100);
        if (name.find(av.inUse()) == name.npos || av.inUse().empty()) return std::printf("FAIL the banner of another weapon: %s\n", av.inUse().c_str()), 1;
        break;
    }
    for (const auto& [color, name] : colors) {
        av.prepare(color);
        while (av.loading()) Sleep(1);
        for (UINT i = 0; i < views; i++)
            for (double tt : ts) {
                const int turn = kills ? kills : int(i) + 1;
                av.show(sound, turn, head, int(i), 100);
                const float background[4]{.33f, .36f, .4f, 1};
                x->ClearRenderTargetView(v.Get(), background);
                x->OMSetRenderTargets(1, v.GetAddressOf(), nullptr);
                av.draw(x.Get(), float(L), float(A), 100 + tt);
                x->CopyResource(c.Get(), t.Get());
                D3D11_MAPPED_SUBRESOURCE m;
                if (FAILED(x->Map(c.Get(), 0, D3D11_MAP_READ, 0, &m))) return 1;
                const UINT x0 = L / 2 - Q / 2, y0 = A * 8 / 10 - Q / 2, ox = UINT(k % perRow) * Q / 2,
                    oy = UINT(k / perRow) * Q / 2;
                long changed = 0;
                for (UINT y = 0; y < Q; y += 2)
                    for (UINT z = 0; z < Q; z += 2) {
                        int s[3]{};
                        for (UINT b = 0; b < 4; b++) {
                            const UINT yy = y0 + y + (b >> 1);
                            const auto* p = static_cast<unsigned char*>(m.pData) + (yy < A ? yy : A - 1) * m.RowPitch
                                + (x0 + z + (b & 1)) * 4;
                            for (int f = 0; f < 3; f++) s[f] += p[f];
                        }
                        changed += std::abs(s[0] / 4 - 84) > 12;
                        if (saves) {
                            auto* o = &img[(size_t(H - 1 - oy - y / 2) * W + ox + z / 2) * 3];
                            for (int f = 0; f < 3; f++) o[2 - f] = static_cast<unsigned char>(s[f] / 4);
                        }
                    }
                x->Unmap(c.Get(), 0);
                k++;
                if (!av.error().empty() || (tt > .5 && tt < 1.5 && changed < 1500)) {
                    bad++;
                    std::printf("FAIL %s turn %d: %ld points, %s\n", name.c_str(), turn, changed, av.error().c_str());
                }
            }
    }
    if (saves) {
        std::ofstream f(a[2], std::ios::binary);
        const UINT step = (W * 3 + 3) & ~3u;
        BITMAPFILEHEADER h{0x4d42, 54 + step * H, 0, 0, 54};
        BITMAPINFOHEADER b{40, LONG(W), LONG(H), 1, 24, 0, 0, 0, 0, 0, 0};
        f.write(reinterpret_cast<char*>(&h), 14);
        f.write(reinterpret_cast<char*>(&b), 40);
        const char nothing[4]{};
        for (UINT y = 0; y < H; y++) {
            f.write(reinterpret_cast<char*>(&img[size_t(y) * W * 3]), W * 3);
            f.write(nothing, step - W * 3);
        }
    }
    std::printf("%s %zu banners, %zu images, %d with problems\n", bad ? "FAIL" : "ok   ", colors.size(), k, bad);
    return bad ? 1 : 0;
}

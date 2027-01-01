// How long the graphics card works on each frame. The answer comes a few frames later, so nothing waits for it.
#pragma once
#include <array>
#include <d3d11.h>
#include <wrl/client.h>

class GpuTimer {
public:
    void begin(ID3D11Device* d, ID3D11DeviceContext* c);
    void end(ID3D11DeviceContext* c);
    float ms() const { return ms_; }  // of the last frame answered; 0 before the first one

private:
    struct Frame {
        Microsoft::WRL::ComPtr<ID3D11Query> clock, start, finish;
        bool asked = false;
    };
    void read(ID3D11DeviceContext* c, Frame& f);
    std::array<Frame, 4> frames_;
    size_t current_ = 0;
    bool open_ = false;
    float ms_ = 0;
};

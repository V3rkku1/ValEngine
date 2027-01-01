#include "engine/render/gpu_timer.h"

void GpuTimer::begin(ID3D11Device* d, ID3D11DeviceContext* c) {
    for (Frame& f : frames_) read(c, f);
    Frame& f = frames_[current_];
    if (f.asked) return;  // the card is behind: this frame is not measured
    if (!f.finish) {
        const D3D11_QUERY_DESC clock{D3D11_QUERY_TIMESTAMP_DISJOINT, 0}, stamp{D3D11_QUERY_TIMESTAMP, 0};
        if (FAILED(d->CreateQuery(&clock, &f.clock)) || FAILED(d->CreateQuery(&stamp, &f.start)) || FAILED(d->CreateQuery(&stamp, &f.finish)))
            return;
    }
    c->Begin(f.clock.Get());
    c->End(f.start.Get());
    open_ = true;
}

void GpuTimer::end(ID3D11DeviceContext* c) {
    if (!open_) return;
    open_ = false;
    Frame& f = frames_[current_];
    c->End(f.finish.Get());
    c->End(f.clock.Get());
    f.asked = true;
    current_ = (current_ + 1) % frames_.size();
}

void GpuTimer::read(ID3D11DeviceContext* c, Frame& f) {
    if (!f.asked) return;
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock;
    UINT64 start = 0, finish = 0;
    const auto get = [&](ID3D11Query* q, void* to, UINT size) { return c->GetData(q, to, size, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK; };
    if (!get(f.clock.Get(), &clock, sizeof clock) || !get(f.start.Get(), &start, sizeof start) || !get(f.finish.Get(), &finish, sizeof finish)) return;
    f.asked = false;
    if (!clock.Disjoint && clock.Frequency && finish >= start) ms_ = float(double(finish - start) * 1000 / double(clock.Frequency));
}

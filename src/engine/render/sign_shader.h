// HLSL of sign.cpp, compiled when the application starts.
#pragma once

static const char kShader[] = R"(
// q: where the first letter ends (world y), exposure, how much it went up
cbuffer C : register(b0) {
    row_major float4x4 vp;
    float4 q;
};

struct V {
    float4 p : SV_Position;
    float2 uv : U;
    float light : L;
    float y : Y;
};

V vs(float3 p : P, float3 t : T) {
    V o;
    o.p = mul(vp, float4(p + float3(0, 0, q.z), 1));
    o.uv = t.xy;
    o.light = t.z;
    o.y = p.y;
    return o;
}

Texture2D tShape : register(t0);
SamplerState sa : register(s0);

float4 ps(V i) : SV_Target {
    float a = i.uv.x < 0 ? 1 : tShape.Sample(sa, max(i.uv, 0)).r;
    clip(a - .02);
    float3 c = i.y < q.x ? float3(.62, .40, 1.9) : float3(1.7, 1.7, 1.75);  // the lilac of the HUD and white, bright enough for the open sky
    return float4(c * i.light / q.y, a);
}
)";

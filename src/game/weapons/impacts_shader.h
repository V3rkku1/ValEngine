// HLSL of impacts.cpp, compiled when the application starts.
#pragma once

// The mark is projected: a thin box around the point, painted only where the surface already drawn passes inside it. Positions
// measured from the eye.
static const char* const kFxMark = R"(
// p.w: half side; n.w: half height; a.w: strength; screen.z: 0 multiplies the background, 1 covers, 2 darkens by the red, 3 adds
// light of the glow color; tone.w: 1 single channel texture, 2 mirrored; screen.z: kind; glow.w: 1 fades towards the edge
cbuffer Q : register(b0) {
    row_major float4x4 vp, inv;
    float4 p, n, a, screen, tone, glow;
};

Texture2D<float> prof : register(t0);
Texture2D tMark : register(t1);
SamplerState s0 : register(s0);

float4 vs(uint i : SV_VertexID) : SV_Position {
    static const uint q[36] = {0,3,1,0,2,3, 4,5,7,4,7,6, 0,1,5,0,5,4, 2,7,3,2,6,7, 0,6,2,0,4,6, 1,3,7,1,7,5};
    uint k = q[i];
    float3 c = float3(k & 1, k >> 1 & 1, k >> 2) * 2 - 1;
    return mul(vp, float4(p.xyz + (a.xyz * c.x + cross(n.xyz, a.xyz) * c.y) * p.w + n.xyz * c.z * n.w, 1));
}

float3 where(int2 q) {
    float2 u = (q + .5) / screen.xy * 2 - 1;
    float4 w = mul(inv, float4(u.x, -u.y, max(prof.Load(int3(q, 0)), 1e-7), 1));
    return w.xyz / w.w;
}

float4 ps(float4 s : SV_Position) : SV_Target {
    int2 q = int2(s.xy);
    float3 w = where(q), d = w - p.xyz;
    float high = dot(d, n.xyz);
    if (abs(high) > n.w) discard;
    float2 uv = float2(dot(d, a.xyz), dot(d, cross(n.xyz, a.xyz))) / p.w * .5 + .5;
    if (any(uv < 0) || any(uv > 1)) discard;
    float3 x1 = where(q + int2(1, 0)) - w, x0 = w - where(q - int2(1, 0)), y1 = where(q + int2(0, 1)) - w,
        y0 = w - where(q - int2(0, 1));
    float3 dx = dot(x1, x1) < dot(x0, x0) ? x1 : x0, dy = dot(y1, y1) < dot(y0, y0) ? y1 : y0;
    float3 f = cross(dx, dy);
    if (abs(dot(f, n.xyz)) < .35 * length(f)) discard;
    float2 gx = float2(dot(dx, a.xyz), dot(dx, cross(n.xyz, a.xyz))) / p.w * .5,
        gy = float2(dot(dy, a.xyz), dot(dy, cross(n.xyz, a.xyz))) / p.w * .5;
    if (tone.w > 1.5) {
        uv.x = 1 - uv.x;
        gx.x = -gx.x;
        gy.x = -gy.x;
    }
    float4 t = tMark.SampleGrad(s0, uv, gx, gy);
    if (fmod(tone.w, 2) > .5) t.rgb = t.rrr;
    if (screen.z < 0) {
        // dent (M_Permafrost_Impact_Decal): the circle starts at tone.x and takes tone.y; as it fades, the texture eats it by tone.z
        float circle = smoothstep(tone.x, tone.x + tone.y, 1 - length(uv - .5));
        float inside = 1 - smoothstep(a.w, a.w + .1, lerp(1 - circle, t.r, tone.z));
        inside *= smoothstep(0, 1, circle / .6) * lerp(.5, 1, smoothstep(0, .5, a.w));
        return float4(lerp(.5, smoothstep(0, 1, t.r), inside).xxx, 1);
    }
    if (screen.z > 2) {
        float edge = saturate(1.4 - 2.8 * length(uv - .5));
        return float4(t.rgb * lerp(1, t.rgb * edge * edge, glow.w) * glow.rgb, a.w);
    }
    if (screen.z > 1) return float4(0, 0, 0, t.r * tone.x * a.w);
    if (screen.z > 0) return float4(t.rgb * screen.w, t.a * a.w);
    return float4(lerp(.5, clamp(lerp(-tone.x, 1 + tone.x, t.rgb), tone.y, tone.z), a.w), 1);
}
)";

// A model stuck in the wall, lit only by the general light and by which side faces the sun.
static const char* const kFxDart = R"(
cbuffer Q : register(b0) {
    row_major float4x4 vp;
    row_major float4x4 m;
    float4 light;
};

struct Corner { float3 p, n; float2 uv; };
StructuredBuffer<Corner> corners : register(t0);
Texture2D tColor : register(t1);
SamplerState s0 : register(s0);

struct V { float4 p : SV_Position; float3 n : N; float2 uv : U; };

V vs(uint i : SV_VertexID) {
    Corner c = corners[i];
    V o;
    o.p = mul(vp, float4(mul(float4(c.p, 1), m).xyz, 1));
    o.n = mul(c.n, (float3x3)m);
    o.uv = c.uv;
    return o;
}

float4 ps(V v) : SV_Target {
    return float4(tColor.Sample(s0, v.uv).rgb * light.w * (1 + .5 * dot(normalize(v.n), light.xyz)), 1);
}
)";

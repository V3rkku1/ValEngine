// HLSL of kill_banner.cpp, compiled when the application starts.
#pragma once

// The color math is that of the game's interface: texture times color in linear light, converted to the screen curve and blended
// in it.
// psM is the AnimatedUMG_Mat material: the drawing vanishes or appears in parts, in the order the dissolve texture dictates.
static const char* const kFx = R"(
// m, t: rectangle on screen; mat: place in the material; ex: dissolved, material opacity; who: color of the portrait of an agent, 1
// when the texture is one
cbuffer Q : register(b0) { float4 m, t, uv, color, mat, ex, who; };

Texture2D tex : register(t0);
Texture2D dis : register(t1);
Texture2D cover : register(t2);
SamplerState s0 : register(s0);

struct V {
    float4 p : SV_Position;
    float2 u : U;
    float2 r : R;
};

V vs(uint i : SV_VertexID) {
    float2 q = float2(i & 1, i >> 1);
    V o;
    float2 p = m.xy * q.x + m.zw * q.y + t.xy;
    o.p = float4(p.x * t.z - 1, 1 - p.y * t.w, 0, 1);
    o.u = lerp(uv.xy, uv.zw, q);
    o.r = q * mat.xy + mat.zw;
    return o;
}

float3 screen(float3 c) {
    c = saturate(c);
    return c <= .0031308 ? c * 12.92 : 1.055 * pow(c, 1 / 2.4) - .055;
}

// The portrait of Phaseguard: the agent mirrored, inside a circle, in shades of one color.
float4 picture(float2 u) {
    if (who.w == 0) return tex.Sample(s0, u);
    float4 c = tex.Sample(s0, float2(1 - u.x, u.y));
    if (c.a < .25 || dot(u - .5, u - .5) > .25) return 0;
    float light = dot(c.rgb, float3(.3, .59, .11)) * c.a;
    float3 q = pow(who.rgb, .8);
    float3 sel = light >= .5 ? 1 - 2 * (1 - light) * (1 - q) : 2 * light * q;
    return float4(saturate(q * sel + 7 * light * light * q), 1);
}

float4 ps(V i) : SV_Target {
    float4 c = picture(i.u) * color;
    return float4(screen(c.rgb), saturate(c.a));
}

float4 psM(V i) : SV_Target {
    float4 c = picture(i.u) * color;
    c.rgb *= c.a;
    c += cover.Sample(s0, i.r);
    float a = saturate(c.a * saturate(1 + dis.Sample(s0, i.r).r - 2 * ex.x) / .7);
    return float4(screen(c.rgb), a * ex.y);
}
)";

// HLSL of glass.cpp, compiled when the application starts.
#pragma once

static const char kGlassShader[] = R"(
cbuffer C : register(b0) {
    row_major float4x4 vp;
    float4 eye, sun, lo, hi;  // w: nothing, nothing, joints, milk
};

struct V {
    float4 p : SV_Position;
    float3 w : W;
    nointerpolation float3 n : N;
};
static const float2 kQuad[6] = { {0,0},{1,0},{1,1},{0,0},{1,1},{0,1} };

V vs(uint i : SV_VertexID) {
    uint face = i / 6, axis = face / 2;
    float side = face % 2;
    float2 q = kQuad[i % 6];
    float3 k = axis == 0 ? float3(side, q) : axis == 1 ? float3(q.x, side, q.y) : float3(q, side);
    V o;
    o.w = lerp(lo.xyz, hi.xyz, k);
    o.n = float3(axis == 0, axis == 1, axis == 2) * (side * 2 - 1);
    o.p = mul(vp, float4(o.w, 1));
    return o;
}

Texture2D tScene : register(t0);
SamplerState sa : register(s0);

// How much of the pixel a line of this half width covers, d away from its middle; thin ones fade instead of flickering.
float lineAt(float d, float width, float pixel) {
    pixel = max(pixel, .001);
    return saturate((width - d) / pixel + .5) * saturate(width * 2 / pixel);
}

float4 ps(V i) : SV_Target {
    float3 v = normalize(i.w - eye.xyz), n = i.n;
    float facing = -dot(v, n);
    clip(facing);
    float2 at, from, to;
    if (abs(n.z) > .5) { at = i.w.xy; from = lo.xy; to = hi.xy; }
    else if (abs(n.x) > .5) { at = i.w.yz; from = lo.yz; to = hi.yz; }
    else { at = i.w.xz; from = lo.xz; to = hi.xz; }
    float2 pixel = fwidth(at);
    float3 r = reflect(v, n);
    float4 s = mul(vp, float4(r, 0));
    // what is out of the screen is not known: there it fades to the color of a cloudy sky
    float2 q = s.xy / max(s.w, .001);
    float known = s.w > .001 ? smoothstep(1, .75, max(abs(q.x), abs(q.y))) : 0;
    float3 mirrored = lerp(float3(.42, .38, .46), tScene.SampleLevel(sa, clamp(q, -1, 1) * float2(.5, -.5) + .5, 0).rgb, known);
    float shine = .05 + .75 * pow(1 - saturate(facing), 4);
    float3 c = mirrored * shine;
    float a = shine;
    // the body of the glass: a little green and white
    float body = .07 + hi.w;
    c += float3(.55, .74, .76) * body * (1 - a);
    a += body * (1 - a);
    // where the sheets meet, and the polished edge
    float2 edge = min(at - from, to - at);
    float lines = max(lineAt(edge.x, 4, pixel.x), lineAt(edge.y, 4, pixel.y));
    if (lo.w > 0) {
        float2 g = abs(frac((at - from) / lo.w + .5) - .5) * lo.w;
        lines = max(lines, .55 * max(lineAt(g.x, 1.6, pixel.x), lineAt(g.y, 1.6, pixel.y)));
    }
    lines *= .7;
    c = lerp(c, float3(.92, .97, 1), lines);
    a = lerp(a, 1, lines);
    c += pow(saturate(dot(r, sun.xyz)), 1400) * float3(9, 7.5, 5.5);
    return float4(c, a);
}
)";

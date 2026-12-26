// The launcher's background, as one full-screen pixel shader (included as a
// C++ string by gfx.cpp).
//
// Everything is one image: a sheet of paper, burnt away on the left where the
// menus are. The sheet is the disc's own artwork when there is one, plain
// paper otherwise. A second, blank sheet lies on top until the game is
// installed; the hole burning in it is the installation's progress.
R"HLSL(
cbuffer Scene : register(b0) {
    float2 res;        // pixels
    float  time;       // seconds
    float  unit;       // pixels per layout unit
    float4 artMap;     // artwork: offset.xy and size.zw, in pixels
    float4 logoRect;   // title artwork, in pixels
    float4 slab;       // the main button, in pixels (w = 0: none)
    float4 slabState;  // hover, press, enabled, opacity
    float4 hole;       // hole in the blank sheet: centre.xy and radius (pixels), w = blank sheet present
    float  column;     // x of the burnt column's edge, in pixels
    float  artMix;     // 0 plain paper, 1 artwork
    float  logoMix;
    float  heat;       // 0 quiet .. 1 burning
    float  dim;        // 0 .. 1, darkens everything (game running)
    float3 pad;
};
Texture2D artTex   : register(t0);
Texture2D noiseTex : register(t1);   // r, g: cloud noise; b: fine fibres; a: white noise
Texture2D logoTex  : register(t2);
SamplerState wrapS  : register(s0);
SamplerState clampS : register(s1);

float4 vs(uint id : SV_VertexID) : SV_Position {
    float2 p = float2((id << 1) & 2, id & 2);
    return float4(p * float2(2, -2) + float2(-1, 1), 0, 1);
}

// The noise tile repeats every `period` layout units; its features are about a quarter of that.
float4 noise(float2 p, float period) {
    return noiseTex.SampleLevel(wrapS, p / period, max(0, log2(512.0 / (period * unit)) + 0.35));
}

// Plain paper in the greys of the original artwork: soft clouding, short
// fibres in two directions, and a little tooth.
float3 paper(float2 q) {
    float2 bend = (noise(q, 1100).rg - 0.5) * 90;
    float cloud = noise(q, 1500).r * 0.6 + noise(q + 170, 380).g * 0.4 - 0.5;
    float f1 = noise((q + bend) * float2(0.32, 2.1), 210).b, f2 = noise((q - bend) * float2(1.9, 0.36) + 90, 190).b;
    float fibre = (max(f1, f2) - 0.5) * smoothstep(0.40, 0.66, noise(q + 33, 300).r);
    float grain = noise(q, 260).a - 0.5;
    float v = 0.415 + cloud * 0.115 + fibre * 0.034 + grain * 0.020;
    return v * float3(0.965, 1.0, 1.02);
}

float3 fire(float x) {   // 0 dark red .. 1 pale yellow
    return float3(1.0, 0.11 + 0.62 * x * x, 0.015 + 0.30 * x * x * x) * (0.35 + 1.15 * x);
}

// Lays a burnt sheet over `under`. d is the distance to the burnt edge in
// layout units, positive where there is still paper; k scales the scorched
// band; hot is how much of the edge is still alight.
float3 burn(float3 sheet, float3 under, float d, float2 q, float k, float hot, float shadow) {
    float n = noise(q, 210).r - 0.5, f = noise(q + 71, 60).g - 0.5;
    float s = d + (n * 60 + f * 14) * k;
    // scorched: ochre, then brown, then char
    float ochre = 1 - smoothstep(6 * k, 84 * k, s);
    float brown = 1 - smoothstep(2 * k, 36 * k, s);
    float black = 1 - smoothstep(0, 13 * k, d + f * 12 * k);
    float3 c = sheet;
    c = lerp(c, c * float3(1.02, 0.80, 0.40), ochre * 0.80);
    c = lerp(c, c * float3(0.46, 0.29, 0.12), brown * 0.92);
    c = lerp(c, float3(0.020, 0.015, 0.012), black);

    // the live part of the edge wanders slowly along it
    float w1 = noise(q + float2(0, -time * 7), 430).g;
    float w2 = noise(q + float2(time * 11, time * 4), 130).r;
    float alive = smoothstep(0.62 - 0.34 * hot, 0.86 - 0.30 * hot, w1 * 0.62 + w2 * 0.46);
    float line_ = exp(-abs(d - 1.2 * k) / (1.15 * max(k, 0.7)));
    float glow = exp(-abs(d) / (15 * k));
    float3 light = fire(saturate(0.30 + 0.75 * w2 * line_)) * line_ * alive * 1.35
                 + float3(1.0, 0.30, 0.05) * glow * alive * 0.16;

    float cover = smoothstep(-0.8, 0.8, d);
    float3 below = under * lerp(1, 1 - 0.62 * exp(-max(-d, 0) / (34 * k)), shadow);
    return lerp(below, c, cover) + light;
}

float box(float2 p, float2 c, float2 h) {
    float2 q = abs(p - c) - h;
    return -(length(max(q, 0)) + min(max(q.x, q.y), 0));
}

float4 ps(float4 pos : SV_Position) : SV_Target {
    float2 p = pos.xy, q = p / unit;
    float2 size = res / unit;

    // Behind the paper: soot, and smoke drifting up.
    float smoke = noise(q + float2(time * 3, time * 9), 760).r * noise(q * 0.8 + float2(-time * 4, time * 6), 420).g;
    float3 dark = float3(0.030, 0.033, 0.037) + smoke * float3(0.050, 0.056, 0.064);

    // The artwork, or nothing yet.
    float3 sheet = dark;
    if (artMix > 0) {
        float3 art = artTex.Sample(clampS, (p - artMap.xy) / artMap.zw).rgb;
        art = lerp(dot(art, float3(0.3, 0.59, 0.11)).xxx, art, 1.12);
        art = saturate((art - 0.40) * 1.10 + 0.40);
        sheet = lerp(sheet, art, artMix);
    }
    // The title is ink on that sheet; its pale halo stays part of the paper.
    if (logoMix > 0) {
        float2 uv = (p - logoRect.xy) / logoRect.zw;
        if (all(uv > 0) && all(uv < 1)) {
            float4 l = logoTex.Sample(clampS, uv);
            float ink = l.a * (1 - dot(l.rgb, float3(0.3, 0.59, 0.11)));
            sheet *= 1 - ink * 0.95 * logoMix;
        }
    }
    // Light falls from the upper right; corners go dark.
    float2 v = (q / size - float2(0.66, 0.40)) * float2(1.0, 1.15);
    float shade = 1.06 - 0.95 * dot(v, v);
    sheet *= shade;

    // The burnt column, ragged at three scales.
    float edge = (noise(float2(q.y, 0), 640).r - 0.5) * 120 + (noise(q, 170).g - 0.5) * 46 + (noise(q, 46).r - 0.5) * 13;
    float dc = q.x - column / unit + edge;

    // The blank sheet above, with its hole.
    if (hole.w > 0) {
        float2 h = (p - hole.xy) / unit;
        float r = hole.z / unit;
        float a = (noise(q + 300, 330).r - 0.5) * 150 + (noise(q + 40, 120).g - 0.5) * 44 + (noise(q, 40).r - 0.5) * 11;
        float dh = length(h * float2(1, 1.12)) - r + a * saturate(r / 170);
        if (r < 1) dh = 1000;
        float3 blank = paper(q + 500) * shade * 1.08;
        sheet = lerp(sheet, burn(blank, sheet, dh, q + 13, 1, 0.35 + 0.65 * heat, 1), hole.w);
    }
    float3 c = burn(sheet, dark, dc, q, 1, heat, 0);

    // The main button: a scrap of the same paper that survived.
    if (slab.z > 0) {
        float2 s = slab.zw / unit;
        float ds = box(q, (slab.xy + slab.zw * 0.5) / unit, s * 0.5 - 1);
        ds += (noise(q + 900, 150).r - 0.5) * 13 + (noise(q + 200, 34).g - 0.5) * 5;
        float3 scrap = paper(q + 1300) * lerp(0.26, 1.50 + 0.16 * slabState.x - 0.22 * slabState.y, slabState.z);
        float3 with = burn(scrap, c, ds, q + 40, 0.17, lerp(-0.6, 0.10 + 1.0 * slabState.x, slabState.z), 0);
        c = lerp(c, with, slabState.w);
    }

    c *= 1 - 0.62 * dim;
    // A trace of noise: no banding in the dark gradients.
    c += (noiseTex.Load(int3(int2(p) & 511, 0)).a - 0.5) / 160.0;
    return float4(c, 1);
}
)HLSL"

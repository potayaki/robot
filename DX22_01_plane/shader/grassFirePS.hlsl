#include "common.hlsl"

// The clump keeps its root positions as successive particles crossfade over it.
float3 RootVariation(float seed)
{
    return frac(sin(seed + float3(0.0, 25.7, 61.3)) * 4158.243);
}

float4 main(PS_IN input) : SV_Target
{
    float2 p = float2(2.0 * input.tex.x - 1.0, 1.0 - input.tex.y);
    float phase = material.Shininess;
    float patch = material.Ambient.x;
    float wind = material.Ambient.y;
    float density = 0.0;
    float heat = 0.0;
    // Slender wisps grow out of individual blades; gaps let the soil and grass show through.
    [unroll]
    for (int i = 0; i < 7; ++i)
    {
        float3 shape = RootVariation(patch + i * 13.41);
        float x = (i - 3.0) * 0.213 + (shape.x - 0.5) * 0.23;
        float root = 0.012 + 0.090 * shape.z;
        float pulse = sin(phase * (0.86 + 0.26 * shape.x) + 11.0 * shape.y);
        float height = min(0.98 - root, (0.33 + 0.72 * shape.y) * (0.89 + 0.11 * pulse));
        float rise = saturate((p.y - root) / height);

        float bend = (0.16 + 0.22 * shape.x) * wind + 0.13 * pulse;
        float ripple = 0.059 * sin(6.7 * rise - phase + 15.0 * shape.z);
        float axis = x + rise * (bend * rise + ripple);
        // A narrow foot widens above the blade, then narrows and curls into the wind.
        float width = (0.067 + 0.117 * shape.z) * (1.0 - rise) * saturate(rise * 13.0);
        float edge = min(width - abs(p.x - axis), min(p.y - root, root + height - p.y));
        float aa = clamp(fwidth(edge), 0.012, 0.090);
        float body = smoothstep(-aa, aa + width * 0.46, edge);
        body *= (0.72 + 0.26 * shape.x) * smoothstep(0.0, 0.15, rise);
        density = max(density, body);
        heat = max(heat, body * smoothstep(0.0, 0.070, edge) * (1.0 - 0.65 * rise));
    }

    float3 color = lerp(material.Diffuse.rgb, float3(1.0, 0.59, 0.095), smoothstep(0.01, 0.30, heat));
    color = lerp(color, float3(1.0, 0.86, 0.39), smoothstep(0.31, 0.68, heat));
    return float4(color, material.Diffuse.a * density);
}

#include "common.hlsl"

float4 main(PS_IN input) : SV_Target
{
    float2 p = input.tex * 2.0 - 1.0;
    if (material.Shininess > 0.5)
    {
        // A tapered droplet with a dark lower lip and a small reflected highlight.
        p.x /= 0.7 + 0.24 * p.y;
        float radius = length(p);
        float aa = clamp(fwidth(radius), 0.015, 0.15);
        float opacity = 1.0 - smoothstep(0.9 - aa, 0.9 + aa, radius);
        float shine = 1.0 - smoothstep(0.08, 0.25, length((p - float2(-0.21, -0.3)) * float2(1.2, 0.8)));
        float light = saturate(0.95 - 0.32 * p.y - 0.35 * radius);
        return float4(lerp(material.Diffuse.rgb * light, float3(1, 0.87, 0.62), shine), material.Diffuse.a * opacity);
    }

    // Overlapping lobes soften the top of the dust kicked out by each hoof.
    float d = min(length((p - float2(-0.30, 0.12)) / float2(0.59, 0.52)),
                  length((p - float2(0.08, -0.15)) / float2(0.59, 0.66)));
    d = min(d, length((p - float2(0.46, 0.20)) / float2(0.48, 0.44)));
    float density = 1.0 - smoothstep(0.25, 1.0, d);
    float3 tint = material.Diffuse.rgb * (0.86 - 0.16 * p.y);
    return float4(tint, material.Diffuse.a * density);
}

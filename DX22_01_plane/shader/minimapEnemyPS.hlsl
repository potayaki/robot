#include "common.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

float4 main(PS_IN input) : SV_Target
{
    float4 spark = g_Texture.Sample(g_SamplerState, input.tex);
    float intensity = spark.r * spark.a;

    // Preserve the spark's original brightness on black while covering green markers under its red core.
    // Only the dim outer fringe fades into the background.
    const float fringe = 0.125f;
    float coverage = saturate(intensity / fringe);
    return float4(input.col.rgb * max(intensity, fringe), input.col.a * coverage);
}

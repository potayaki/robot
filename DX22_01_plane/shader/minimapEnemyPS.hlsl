#include "common.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

float4 main(PS_IN input) : SV_Target
{
    float4 spark = g_Texture.Sample(g_SamplerState, input.tex);
    float intensity = spark.r * spark.a;

    // ミニマップで敵と緑の印が重なる場合、赤い印の中心には背景色を透かさない。
    // 暗い縁だけ明るさに応じて透明にし、光の輪郭を背景になじませる。
    const float fringe = 0.125f;
    float coverage = saturate(intensity / fringe);
    return float4(input.col.rgb * max(intensity, fringe), input.col.a * coverage);
}

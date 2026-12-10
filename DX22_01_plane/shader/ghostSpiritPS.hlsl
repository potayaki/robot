#include "common.hlsl"

float4 main(in PS_IN input) : SV_Target
{
    // 四角形を円形に切り抜き、霊の光の中心から各画素までの距離を求める。
    float2 p = input.tex * 2.0f - 1.0f;
    float radius = length(p);
    clip(1.0f - radius);

    // 中心だけ白く光らせ、外側では元の色を残したまま透明に近づける。
    float glow = 1.0f - smoothstep(0.15f, 1.0f, radius);
    float core = 1.0f - smoothstep(0.0f, 0.35f, radius);
    return float4(lerp(input.col.rgb, float3(1, 1, 1), core), input.col.a * glow);
}

#include "common.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

// ピクセルシェーダーのエントリポイント
float4 main(in PS_IN input) : SV_Target
{
    float4 color;

    // 照明計算をせず、指定 UV の画像色に頂点の色と透明度を掛ける。
    color = g_Texture.Sample(g_SamplerState, input.tex);
    color *= input.col;

    return color;
}

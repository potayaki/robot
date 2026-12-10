#include"common.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

float4 main(in PS_IN input)  : SV_Target
{
    float4 color;

    // 画像を持つ材質は UV で表面の色を読み、頂点で求めた照明色を掛ける。画像がなければ材質の色を使う。
    if (material.TextureEnable)
    {
        color = g_Texture.Sample(g_SamplerState, input.tex);
        color *= input.col;

    }
    else
    {
        color = input.col * material.Diffuse;
    }

    return color;
}


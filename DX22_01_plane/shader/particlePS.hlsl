#include "common.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

float4 main(in PS_IN input) : SV_Target
{
    // 画像を使わない粒では、頂点色の赤成分を割合として材質の基本色と発光色を混ぜる。
    if (!material.TextureEnable)
    {
        float3 color = lerp(material.Diffuse.rgb, material.Emission.rgb, input.col.r);
        return float4(color, material.Diffuse.a * input.col.a);
    }

    // 画像付きの粒では画像、頂点色、材質色を掛ける。三つの透明度も掛かり、薄く消える粒を表せる。
    return g_Texture.Sample(g_SamplerState, input.tex) * input.col * material.Diffuse;
}

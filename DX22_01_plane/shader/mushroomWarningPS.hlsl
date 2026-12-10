#include "common.hlsl"
Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

float4 main(in PS_IN input) : SV_Target
{
    // キノコの自爆予告に使う表面色を取得する。画像のないモデルにも材質の色で同じ処理を使える。
    float4 surface = material.TextureEnable
        ? g_Texture.Sample(g_SamplerState, input.tex) : material.Diffuse;

    // 明暗を残しつつ赤成分に下限を設け、暗い部分にも警告を出す。透明度は元の形のまま引き継ぐ。
    float brightness = saturate(dot(surface.rgb * input.col.rgb, float3(0.299, 0.587, 0.114)));
    return float4(0.65 + brightness * 0.35, brightness * 0.06, brightness * 0.04,
        surface.a * input.col.a);
}

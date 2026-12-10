#include "common.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

cbuffer EnemyTintBuffer : register(b7)
{
    float4 EnemyTintColor; // RGB は変更先の体色、A はその色を混ぜる割合。
    float4 EnemyTintOptions; // X は画像の色を使うモデルかどうか、Y は被弾時の発光の強さ。
};

float4 main(in PS_IN input) : SV_Target
{
    // テクスチャを使うモデルと単色のモデルから、それぞれ元の表面色を取り出す。
    float4 surface = (EnemyTintOptions.x > 0.5 || material.TextureEnable)
        ? g_Texture.Sample(g_SamplerState, input.tex) : material.Diffuse;
    float4 color = surface * input.col;

    // 元の色から明るさを抜き出し、別の色に乗せ替える。敵の種類が変わっても目や体の模様は残る。
    // 平方根で暗い部分の明るさを少し持ち上げ、暗い体色でも形を読み取りやすくする。
    float brightness = sqrt(saturate(dot(color.rgb, float3(0.299, 0.587, 0.114))));
    color.rgb = lerp(color.rgb, EnemyTintColor.rgb * brightness, saturate(EnemyTintColor.a));

    // 被弾時のピンクにも同じ明暗を使い、発光中に目や模様が一色に潰れるのを防ぐ。
    float3 hitColor = lerp(float3(0.66, 0.025, 0.26), float3(1.0, 0.55, 0.75), brightness);
    color.rgb = lerp(color.rgb, hitColor, saturate(EnemyTintOptions.y));
    return color;
}

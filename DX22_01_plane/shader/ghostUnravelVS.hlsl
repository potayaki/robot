#include "common.hlsl"

cbuffer GhostUnravel : register(b8)
{
    float4 skinTint;
    float4 timing;
};

struct GhostPixel
{
    float4 pos : SV_POSITION;
    float4 col : COLOR0;
    float4 localTime : TEXCOORD0;
};

GhostPixel main(VS_IN input)
{
    GhostPixel output;
    float t = timing.x;
    float3 p = input.pos.xyz;

    // 高さ32のモデルを裾が0、頭が1になるよう読み替え、裾に近いほど強くねじって細くする。
    float h = saturate(p.y / 32.0 + 0.5);
    float pull = smoothstep(0.04, 0.94, t);
    float angle = pull * (0.44 + 2.85 * (1.0 - h));
    float s, c;
    sincos(angle, s, c);
    p.xz = float2(c * p.x - s * p.z, s * p.x + c * p.z);
    p.xz *= 1.0 - pull * (0.32 + 0.53 * (1.0 - h));
    p.x += 3.8 * pull * sin(4.0 * h + 2.2 * t);
    p.y += pull * (h - 0.4) * 8.0;
    output.pos = mul(mul(mul(float4(p, 1), World), View), Projection);
    float brightness = sqrt(saturate(dot(input.col.rgb, float3(0.299, 0.587, 0.114))));
    output.col = float4(lerp(input.col.rgb, brightness * skinTint.rgb, saturate(skinTint.a)), 1);

    // 変形前の位置と演出の進行度を渡す。ピクセル側はこの位置から消えかけの布の光る縁を求める。
    output.localTime = float4(input.pos.xyz, t);
    return output;
}

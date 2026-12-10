#include "common.hlsl"
#include "skyFog.hlsli"
#if defined(FOREST_UNDERBRUSH) || defined(FOREST_GROUND_COVER)
#include "foliageSightline.hlsli"
#endif

Texture2D SceneryTexture : register(t0);
SamplerState ScenerySampler : register(s0);

float4 main(float4 position : SV_POSITION, float4 color : COLOR0,
            float2 uv : TEXCOORD0, float3 viewPosition : TEXCOORD1) : SV_Target
{
// 背の高い茂みと地面の草では、機体の手前を間引く範囲が違う。植生の種類に応じて計算を選ぶ。
#ifdef FOREST_UNDERBRUSH
    ClipFoliageSightline(viewPosition, position.xy);
#elif defined(FOREST_GROUND_COVER)
    ClipGroundCoverSightline(viewPosition, position.xy);
#endif
    color *= material.Diffuse;
    if (material.TextureEnable) color *= SceneryTexture.Sample(ScenerySampler, uv);

    // 手前の空き地には輪郭を残し、遠くの風景ほど空の霧の色になじませる。
    return float4(ApplySkyFog(color.rgb, viewPosition, 600), color.a);
}

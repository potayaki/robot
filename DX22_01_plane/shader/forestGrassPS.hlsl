#include "sunShadow.hlsli"
#include "foliageSightline.hlsli"

float4 main(float4 position : SV_POSITION, float3 ambientColor : COLOR0,
            float3 directColor : COLOR1, float3 worldPosition : TEXCOORD0,
            float3 viewPosition : TEXCOORD1) : SV_Target
{
    // 機体の手前を隠す草は一部の画素を間引く。残った画素に照明を適用する。
    ClipGroundCoverSightline(viewPosition, position.xy);

    // 影で弱まるのは直射光だけ。環境光を残すことで、影の中でも葉の色が見える。
    return float4(ambientColor + directColor * SunVisibility(worldPosition), 1);
}

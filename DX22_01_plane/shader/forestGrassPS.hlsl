#include "sunShadow.hlsli"
#include "foliageSightline.hlsli"

float4 main(float4 position : SV_POSITION, float3 ambientColor : COLOR0,
            float3 directColor : COLOR1, float3 worldPosition : TEXCOORD0,
            float3 viewPosition : TEXCOORD1) : SV_Target
{
    ClipGroundCoverSightline(viewPosition, position.xy);
    return float4(ambientColor + directColor * SunVisibility(worldPosition), 1);
}

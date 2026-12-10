#include "stagePrimitiveCommon.hlsli"

PrimitivePixelInput main(VS_IN input)
{
    PrimitivePixelInput output;
    output.position = mul(mul(mul(input.pos, World), View), Projection);

    // 縦横の倍率が違う部品にも対応する法線用行列を使う。画像の繰り返しとずれは UV にだけ加える。
    output.worldNormal = mul(float4(input.nrm.xyz, 0), NormalWorld).xyz;
    output.color = input.col * PrimitiveTint;
    output.uv = input.tex * UVTransform.xy + UVTransform.zw;

    // 光が無効な部品には基本の色をそのまま見せるため、環境光を白、直射光をゼロにして渡す。
    output.toLight = -light.Direction.xyz;
    output.ambient = light.Enable ? light.Ambient.rgb : float3(1, 1, 1);
    output.diffuse = light.Enable ? light.Diffuse.rgb : float3(0, 0, 0);
    return output;
}

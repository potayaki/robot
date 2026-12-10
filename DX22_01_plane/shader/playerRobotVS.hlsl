#include "common.hlsl"

// ロボットの装甲は硬い部品として動く。各頂点に割り当てた1本の骨で位置と法線を変換する。
cbuffer RobotBones : register(b6)
{
    matrix Bones[128];
    float4 MuzzleLights[2];
    float4 HitFlash;
}

struct ROBOT_IN
{
    float4 pos : POSITION0;
    float3 nrm : NORMAL0;
    float4 col : COLOR0;
    float2 tex : TEXCOORD0;
    uint bone : BLENDINDICES0;
};

struct RobotPixel
{
    float4 pos : SV_POSITION;
    float4 col : COLOR0;
    float2 tex : TEXCOORD0;
    float2 hit : TEXCOORD1;
};

RobotPixel main(ROBOT_IN input)
{
    RobotPixel output;
    float4 position = mul(input.pos, Bones[input.bone]);
    float4 worldPosition = mul(position, World);
    float4 viewPosition = mul(worldPosition, View);
    output.pos = mul(viewPosition, Projection);
    float3 normal = normalize(mul(mul(float4(input.nrm, 0), Bones[input.bone]), World).xyz);
    float diffuse = saturate(-dot(light.Direction.xyz, normal));
    output.col.xyz = input.col.xyz * (diffuse * light.Diffuse.xyz + light.Ambient.xyz) + material.Emission.xyz;

    // 発射した側の銃口からの距離と面の向きで光量を決め、近くの砲身と装甲に橙色の反射を足す。
    [unroll] for (int side = 0; side < 2; ++side)
    {
        if (MuzzleLights[side].w > 0)
        {
            float3 toFlash = MuzzleLights[side].xyz - worldPosition.xyz;
            float distanceSq = dot(toFlash, toFlash);
            float falloff = saturate(1 - distanceSq / (13.0 * 13.0));
            float facing = saturate(dot(normal, toFlash * rsqrt(max(distanceSq, 0.001))));
            output.col.rgb += float3(2.65, 1.15, 0.36) * MuzzleLights[side].w
                            * falloff * falloff * (0.22 + 0.78 * facing);
        }
    }
    output.col.a = input.col.a * material.Diffuse.a;
    output.tex = input.tex;

    // 被弾時だけカメラに対する面の傾きを計算する。ピクセル側はこの値で装甲の縁を強く光らせる。
    output.hit = 0;
    if (HitFlash.x > 0)
    {
        float3 viewNormal = mul(float4(normal, 0), View).xyz;
        float grazing = 1 - saturate(abs(dot(viewNormal, normalize(-viewPosition.xyz))));
        output.hit = float2(HitFlash.x, grazing * grazing);
    }
    return output;
}

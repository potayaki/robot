#include "common.hlsl"
#include "meadowWind.hlsli"
// 隣の区画とは着火時刻が異なるため、区画ごとに焦げ具合を求めてから地面の色を補間する。
#include "meadowBurn.hlsli"
#include "skyFog.hlsli"
#include "sunShadow.hlsli"

Texture2D GroundTexture : register(t0);
SamplerState GroundSampler : register(s0);

// 格子の四隅に位置固有の乱数を割り当て、その間を補間して地面に連続した焦げむらを作る。
float ScorchNoise(float2 position)
{
    uint2 cell = asuint((int2)floor(position));
    uint4 x = cell.x + uint4(0, 1, 0, 1);
    uint4 z = cell.y + uint4(0, 0, 1, 1);
    uint4 h = (x * 0x8da6b343u) ^ (z * 0xd8163841u);
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    float4 corners = (h >> 8) * (1.0 / 16777216.0);
    float2 f = smoothstep(0, 1, frac(position));
    return lerp(lerp(corners.x, corners.y, f.x), lerp(corners.z, corners.w, f.x), f.y);
}

float4 main(float4 position : SV_POSITION, float4 color : COLOR0,
            float2 uv : TEXCOORD0, float3 viewPosition : TEXCOORD1,
            float3 worldPosition : TEXCOORD2, float3 directColor : COLOR1, float craterOffset : TEXCOORD3) : SV_Target
{
    float3 ground = (color.rgb - directColor * (1 - SunVisibility(worldPosition))) * material.Diffuse.rgb;

    // 頂点色の透明度に入った草の被覆率を読み、クレーターに露出した土の部分では草を減らす。
    float cover = saturate(color.a);
    cover *= 1 - smoothstep(0.3, 3.5, abs(craterOffset));
    float gravelLuma = 0.5;
    if (material.TextureEnable) {
        float3 gravel = GroundTexture.Sample(GroundSampler, uv).rgb;
        gravelLuma = dot(gravel, float3(0.30, 0.59, 0.11));
        // 道には砂利の粒を残し、草地の下では砂利の色を弱めて葉が引き立つようにする。
        ground *= lerp(gravel, float3(0.856, 0.843, 0.813), cover * 0.80);
    }

    // 遠くで草一本ずつが見えなくなっても、草と共通の風で地面の色を帯状に変えて揺れを見せる。
    float2 worldXZ = uv * 190;
    float phase = MeadowPhase();
    float gust = MeadowGust(worldXZ, phase);
    float across = dot(worldXZ, WindAcross);
    float strokes = sin(across * 0.073 + 1.8 * sin(dot(worldXZ, WindAlong) * 0.021));
    float footprint = length(fwidth(worldXZ));
    float visibleStrokes = saturate(1 - footprint * 0.035);
    float wave = saturate(gust * (0.90 + 0.10 * strokes * visibleStrokes));
    float3 tint = lerp(float3(0.91, 0.94, 0.92), float3(1.23, 1.14, 1.04), wave);
    float distanceToEye = length(viewPosition);
    float strength = smoothstep(65, 465, distanceToEye) * (1 - smoothstep(1550, 2950, distanceToEye));
    float3 meadow = ground * lerp(1, tint, cover * strength);
    [branch] if (WindClock.y > 0) {
        float burn = MeadowGroundBurn(worldPosition.xz);
        [branch] if (burn > 0) {
            float2 p = worldPosition.xz;
            float soil = ScorchNoise(p * 0.065);
            float2 fine = float2(dot(p, float2(0.79, 0.37)), dot(p, float2(-0.37, 0.79)));
            float ash = smoothstep(0.61, 0.91, ScorchNoise(fine) + 0.14 * (soil - 0.5));
            ash *= 1 - smoothstep(0.5, 2.0, footprint);

            // 燃え跡にも元の地面の明るさと砂利の濃淡を残し、炭と灰の色を重ねる。
            float lightness = dot(ground, float3(0.30, 0.59, 0.11));
            float3 coal = lerp(float3(0.20, 0.15, 0.12), float3(0.31, 0.25, 0.19), soil);
            float3 charred = lightness * (0.88 + 0.24 * gravelLuma) * (coal + ash * float3(0.09, 0.10, 0.10));

            // 盛り上がった縁や穴の斜面には元の土の色を残し、焦げた地面でも起伏を見分けられるようにする。
            float lip = smoothstep(0.1, 3.5, craterOffset);
            float wall = smoothstep(0.5, 5, -craterOffset) * (1 - smoothstep(6, 18, -craterOffset));
            meadow = lerp(meadow, charred, smoothstep(0.03, 0.94, burn) * (1 - 0.84 * lip - 0.57 * wall));
        }
    }
    return float4(ApplySkyFog(meadow, viewPosition, 600), 1);
}

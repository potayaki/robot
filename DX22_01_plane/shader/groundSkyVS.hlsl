#include "common.hlsl"
#ifdef FOREST_CRATER_GROUND
#include "craterTerrain.hlsli"
#endif

struct GROUND_OUT
{
    float4 position : SV_POSITION;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
    float3 viewPosition : TEXCOORD1;
    float3 worldPosition : TEXCOORD2;
    float3 directColor : COLOR1;
    float craterOffset : TEXCOORD3;
};

GROUND_OUT main(VS_IN input)
{
    GROUND_OUT output;
    output.craterOffset = 0;
    float3 surfaceNormal = input.nrm.xyz;
    float3 baseColor = input.col.rgb;
#ifdef FOREST_CRATER_GROUND
    [branch] if (CraterGrid.w > 0) {
        // 地面の頂点は当たり判定の格子点と一致する。隣の点との高低差から、クレーター表面の傾きも更新する。
        int2 cell = (int2)round((input.pos.xz - CraterGrid.xy) / CraterGrid.z);
        float offset = CraterHeights.Load(int3(cell, 0));
        float2 gradient = float2(CraterHeights.Load(int3(cell + int2(1, 0), 0)) - CraterHeights.Load(int3(cell - int2(1, 0), 0)),
                                 CraterHeights.Load(int3(cell + int2(0, 1), 0)) - CraterHeights.Load(int3(cell - int2(0, 1), 0))) / (2 * CraterGrid.z);
        input.pos.y += offset;
        surfaceNormal.xz -= gradient * surfaceNormal.y;
        output.craterOffset = offset;
        float3 earth = lerp(float3(0.38, 0.235, 0.14), float3(0.59, 0.41, 0.255), smoothstep(-14, 4, offset));
        baseColor = lerp(baseColor, earth, smoothstep(0.15, 3.2, abs(offset)));
    }
#endif
    float4 worldPosition = mul(input.pos, World);
    float4 viewPosition = mul(worldPosition, View);
    output.position = mul(viewPosition, Projection);
    output.viewPosition = viewPosition.xyz;
    output.worldPosition = worldPosition.xyz;

    // 環境光を含む地面の色と、直射光だけの色を渡す。森のピクセルシェーダーはこの差から影を付ける。
    float3 normal = normalize(mul(float4(surfaceNormal, 0), World).xyz);
    float diffuse = saturate(-dot(light.Direction.xyz, normal));
    output.directColor = baseColor * diffuse * light.Diffuse.rgb;
    output.color = float4(baseColor * light.Ambient.rgb + output.directColor, input.col.a);
    output.uv = input.tex;
    return output;
}

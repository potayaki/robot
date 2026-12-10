#include "common.hlsl"

PS_IN main(in VS_IN input)
{
    PS_IN output;

    // ワールド、ビュー、プロジェクション行列を掛け合わせて座標変換を行う
    matrix wvp;
    wvp = mul(World, View);
    wvp = mul(wvp, Projection);
    output.pos = mul(input.pos, wvp);

    // 法線は位置ではなく向きなので4成分目を0にする。モデルの平行移動が照明の向きを変えない。
    float4 normal = float4(input.nrm.xyz, 0.0);
    float4 worldNormal = mul(normal, World);
    worldNormal = normalize(worldNormal);

    // 光が面に正対するほど明るくする。裏向きの面では直射光を0にし、環境光と自己発光を残す。
    float d = -dot(light.Direction.xyz, worldNormal.xyz);

    d = saturate(d);

    output.col.xyz = input.col.xyz *d* light.Diffuse.xyz; // 拡散光の影響を乗算
    output.col.xyz += input.col.xyz * light.Ambient.xyz; // アンビエント光を加算
    output.col.xyz += material.Emission.xyz;
    output.col.a = input.col.a * material.Diffuse.a; // モデルと材質の両方の透明度を使う。

    // テクスチャ座標はそのまま使用
    output.tex = input.tex;

    return output;
}


#include "common.hlsl"

// 当たり判定を可視化する線をカメラから見た座標に移す。
PS_IN main(VS_IN input)
{
    PS_IN output;
    output.pos = mul(mul(mul(input.pos, World), View), Projection);

    // 線の頂点色にデバッグ描画の指定色を掛ける。ステージの照明に左右されずに輪郭を読める。
    output.col = input.col * material.Diffuse;
    output.tex = float2(0, 0);
    return output;
}

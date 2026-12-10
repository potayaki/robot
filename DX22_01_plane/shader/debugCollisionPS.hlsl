#include "common.hlsl"

// 当たり判定の線は頂点で決めた色で描く。直前に描いたモデルの画像が残っていても参照しない。
float4 main(PS_IN input) : SV_Target
{
    return input.col;
}

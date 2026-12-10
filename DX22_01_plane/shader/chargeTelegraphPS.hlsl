#include "common.hlsl"

// 突進の予告は、頂点から受け取った警告色と透明度をそのまま画面に出す。
float4 main(PS_IN input) : SV_Target
{
    return input.col;
}

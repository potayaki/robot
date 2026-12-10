#include "common.hlsl"

PS_IN main(VS_IN input)
{
    PS_IN output;
    output.pos = mul(mul(mul(input.pos, World), View), Projection);

    // 位置だけをカメラに合わせて変換する。予告の赤には照明を掛けず、夜のステージでも読み取れるようにする。
    output.col = input.col;
    output.tex = 0;
    return output;
}

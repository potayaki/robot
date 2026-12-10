#include "common.hlsl"
struct DioramaPixel {
    float4 position : SV_POSITION;
    float3 normal : NORMAL0;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
    float3 local : TEXCOORD1;
    float3 worldPosition : TEXCOORD2;
};
DioramaPixel main(VS_IN input) {
    DioramaPixel output;
    output.position = mul(mul(mul(input.pos, World), View), Projection);

    // 小物の縦横を違う倍率にしても光の向きがずれないよう、面の向きは位置とは別の行列で変換する。
    float3x3 w = (float3x3)World;
    float3x3 cofactor = float3x3(cross(w[1], w[2]), cross(w[2], w[0]), cross(w[0], w[1]));
    output.normal = normalize(mul(input.nrm.xyz, cofactor));
    output.color = input.col;
    output.uv = input.tex;

    // 模型上の位置と展示台全体での位置を両方渡す。台座の模様は前者、影を調べる場所は後者を使う。
    output.local = input.pos.xyz;
    output.worldPosition = mul(input.pos, World).xyz;
    return output;
}

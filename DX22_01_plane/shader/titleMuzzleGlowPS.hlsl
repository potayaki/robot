#include "common.hlsl"

float4 main(PS_IN input) : SV_Target {
    // 銃口を中心にした UV の距離から光量を決める。外側ほど急に透明にして、四角い板の縁を消す。
    float r2 = dot(input.tex, input.tex);
    float fade = saturate(1.0 - r2);
    return float4(input.col.rgb, input.col.a * fade * fade * fade);
}

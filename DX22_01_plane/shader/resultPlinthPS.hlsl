#include "dioramaShadow.hlsli"

struct Input {
    float4 position : SV_POSITION;
    float3 normal : NORMAL0;
    float4 color : COLOR0;
    float3 local : TEXCOORD1;
    float3 worldPosition : TEXCOORD2;
};

float4 main(Input input) : SV_Target {
    float3 n = normalize(input.normal);
    float3 base = input.color.rgb;
    if (n.y > 0.99) {
        // 結果画面の台座の天面に、中心からの距離で旋盤の削り跡と外周の溝を描く。細すぎる線は弱める。
        float radius = length(input.local.xz);
        float frequency = 4.0;
        float resolved = saturate(1.0 - 2.0 * frequency * fwidth(radius));
        float brushing = 0.009 * resolved * cos(6.2831853 * frequency * radius);
        float2 groove = abs(radius - float2(9.38, 9.62));
        float width = max(fwidth(radius), 0.013);
        float rim = 1.0 - smoothstep(0.016, 0.016 + width, min(groove.x, groove.y));
        base = float3(0.30, 0.37, 0.39) + brushing - 0.075 * rim;
    }

    // 主光源には機体の落とす影を掛け、横からの補助光で影になった金属面にも明暗を残す。
    float3 key = normalize(float3(-0.6, 1.0, -0.7));
    float3 fill = normalize(float3(0.85, 0.40, -0.10));
    float visibility = keyVisibility(input.worldPosition);
    float direct = saturate(dot(n, key)) * visibility;
    float3 lighting = float3(0.33, 0.36, 0.39) + direct * float3(0.97, 0.90, 0.78)
                      + 0.18 * saturate(dot(n, fill));
    return float4(base * lighting, 1);
}

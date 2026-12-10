#include "common.hlsl"

// ボスの予告線・着地点・胞子は同じ描画処理を通る。頂点色に詰めた値で模様を切り替える。
// col の順序は模様の種類、ボスの種類、攻撃の進行度、攻撃中かどうか。tex は模様内の座標。
float stroke(float distanceFromLine, float halfWidth, float aa)
{
    return 1.0 - smoothstep(halfWidth - aa, halfWidth + aa, abs(distanceFromLine));
}

float4 main(PS_IN input) : SV_Target
{
    const float mark = input.col.x;
    const float kind = input.col.y;
    const float progress = saturate(input.col.z);
    const float active = input.col.w;
    const float2 uv = input.tex;
    const float3 tint = kind < 0.5 ? float3(1.0, 0.83, 0.08) :   // スライム
                        kind < 1.5 ? float3(1.0, 0.49, 0.08) :   // フライ
                        kind < 2.5 ? float3(1.0, 0.18, 0.09) :   // イノシシ
                                     float3(0.80, 0.28, 1.0);    // キノコ
    const float3 highlight = lerp(tint, 1.0, 0.78);

    if (mark > 3.5) // 空中の急降下ルートを流れる光
    {
        const float pulse = frac(uv.y * 6.0 - progress * 2.0);
        const float dash = smoothstep(0.05, 0.15, pulse) * (1.0 - smoothstep(0.65, 0.78, pulse));
        const float core = 1.0 - smoothstep(0.18, 0.7, abs(uv.x));
        return float4(lerp(tint, highlight, core), dash * (0.4 + 0.55 * core));
    }
    if (mark > 2.5) // 空中を漂う胞子
    {
        const float r = length(uv);
        const float core = 1.0 - smoothstep(0.18, 0.48, r);
        const float halo = 1.0 - smoothstep(0.2, 1.0, r);
        return float4(lerp(tint, highlight, core), halo * sin(3.14159 * progress));
    }

    // 突進は進路の両端と中央線を固定し、矢じりだけを終点へ流して移動方向を示す。
    if (mark < 0.5) // U は進路の横幅、V は突進する方向
    {
        const float x = abs(uv.x);
        const float aa = clamp(fwidth(uv.x), 0.004, 0.075);
        const float rail = stroke(x - 0.945, 0.033, aa);
        const float spine = stroke(x, 0.018, aa);
        const float v = uv.y * 3.0 + x * 0.65 - progress * 1.8;
        const float chevron = stroke(frac(v + 0.5) - 0.5, 0.038, clamp(fwidth(v), 0.008, 0.09))
                            * (1.0 - smoothstep(0.46, 0.60, x));
        const float pulse = 1.0 - smoothstep(0.0, 0.11, abs(uv.y - progress));
        const float3 color = lerp(tint * 0.32, tint, max(spine, rail));
        const float lit = max(chevron, pulse * max(rail, spine));
        return float4(lerp(color, highlight, lit),
                      max(0.18 + 0.08 * active, max(0.94 * rail, max(0.82 * spine, 0.95 * chevron))));
    }

    const float2 p = float2(uv.x, uv.y * 2.0 - 1.0);
    const float r = length(p);
    const float aa = clamp(fwidth(r), 0.004, 0.08);
    if (mark > 1.5) // 着地した直後に薄く広がる土煙の輪
    {
        const float radius = lerp(0.43, 0.98, 1.0 - (1.0 - progress) * (1.0 - progress));
        return float4(float3(1.0, 0.91, 0.70), stroke(r - radius, 0.035, aa) * (1.0 - progress));
    }

    // 外側の輪は攻撃が届く境界。内側の輪を予告中に縮め、被弾するタイミングを見せる。
    const float rim = stroke(r - 0.936, 0.033, aa);
    const float ticks = (1.0 - smoothstep(0.023, 0.045, min(abs(p.x), abs(p.y))))
                      * smoothstep(0.67, 0.72, r) * (1.0 - smoothstep(0.92, 0.97, r));
    const float ringRadius = active > 0.5 ? lerp(0.15, 0.9, frac(progress * 3.0))
                                           : lerp(0.88, 0.08, progress);
    const float ring = stroke(r - ringRadius, 0.027, aa);
    const float ignite = active * saturate(1.0 - progress * 6.0);
    const float detail = max(rim, max(ticks, ring));
    const float3 base = tint * (0.40 + 0.35 * active + 0.25 * ignite);
    const float3 color = lerp(lerp(base, tint, rim), highlight, max(ticks, ring));
    const float inside = 1.0 - smoothstep(1.0 - aa, 1.0, r);
    return float4(color, inside * max(0.20 + 0.16 * active + 0.15 * ignite, detail * 0.96));
}

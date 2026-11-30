#include "common.hlsl"

// CBossEnemy batches ground marks and airborne spores in the same vertex buffer.
// col = (AttackMark, BossKind, phase progress, active); tex is local to each mark.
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
    const float3 tint = kind < 0.5 ? float3(1.0, 0.83, 0.08) :   // Slime
                        kind < 1.5 ? float3(1.0, 0.49, 0.08) :   // Fly
                        kind < 2.5 ? float3(1.0, 0.18, 0.09) :   // Boar
                                     float3(0.80, 0.28, 1.0);    // Mushroom
    const float3 highlight = lerp(tint, 1.0, 0.78);

    if (mark > 3.5) // lights travel along the airborne dive path
    {
        const float pulse = frac(uv.y * 6.0 - progress * 2.0);
        const float dash = smoothstep(0.05, 0.15, pulse) * (1.0 - smoothstep(0.65, 0.78, pulse));
        const float core = 1.0 - smoothstep(0.18, 0.7, abs(uv.x));
        return float4(lerp(tint, highlight, core), dash * (0.4 + 0.55 * core));
    }
    if (mark > 2.5) // airborne spore
    {
        const float r = length(uv);
        const float core = 1.0 - smoothstep(0.18, 0.48, r);
        const float halo = 1.0 - smoothstep(0.2, 1.0, r);
        return float4(lerp(tint, highlight, core), halo * sin(3.14159 * progress));
    }

    if (mark < 0.5) // u spans the lane width; v follows the full rush distance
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
    if (mark > 1.5) // pale, unfilled dust ring after the dive has landed
    {
        const float radius = lerp(0.43, 0.98, 1.0 - (1.0 - progress) * (1.0 - progress));
        return float4(float3(1.0, 0.91, 0.70), stroke(r - radius, 0.035, aa) * (1.0 - progress));
    }

    // Fixed outside rim marks the hit radius. A second ring closes in before impact.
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

#include "common.hlsl"

float4 main(PS_IN input) : SV_Target
{
    // The compact contact spark has a hot center within a diffuse blue-violet discharge.
    if (input.tex.y > 2) {
        float r = length(float2(input.tex.x, input.tex.y - 4));
        float core = 1 - smoothstep(0.10, 0.27, r);
        float inner = 1 - smoothstep(0.20, 0.74, r);
        float3 color = lerp(float3(0.46, 0.13, 1.0), float3(0.12, 0.66, 1.0), inner);
        color = lerp(color, float3(0.99, 1.0, 1.0), core);
        float light = saturate(core + 0.84 * exp2(-3.1 * r * r)) * (1 - smoothstep(0.65, 1.0, r));
        return float4(color, input.col.a * light);
    }
    // The white filament occupies only the center of the much softer outer light.
    float d = abs(input.tex.x);
    float aa = min(0.10, 0.45 * fwidth(d));
    float core = 1 - smoothstep(0.08 - aa, 0.20 + aa, d);
    float sheath = 1 - smoothstep(0.15 - aa, 0.43 + aa, d);
    float glow = exp2(-2.3 * d * d) * (1.0 - smoothstep(0.52, 1.0, d));
    float3 fringe = lerp(float3(0.12, 0.26, 0.96), float3(0.63, 0.22, 1), saturate(0.5 + input.tex.x));
    float3 color = lerp(fringe, input.col.rgb, sheath);
    color = lerp(color, float3(0.93, 0.99, 1), core);
    return float4(color, input.col.a * max(sheath, 0.56 * glow));
}

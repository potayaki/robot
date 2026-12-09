Texture2D Albedo : register(t0);
SamplerState LinearSampler : register(s0);

struct RobotPixel
{
    float4 pos : SV_POSITION;
    float4 col : COLOR0;
    float2 tex : TEXCOORD0;
    float2 hit : TEXCOORD1;
};

float4 main(RobotPixel input) : SV_Target
{
    float4 paint = Albedo.Sample(LinearSampler, input.tex);
    float4 lit = paint * input.col;
    // Select the painted red panels in the albedo, independent of sky and muzzle lighting.
    // Grey joints keep their original contrast and the yellow sensor stays readable.
    float redPanel = smoothstep(0.045, 0.25, paint.r - max(paint.g, paint.b));
    float yellow = smoothstep(0.10, 0.34, paint.g - paint.b);
    float mask = redPanel * (1 - yellow);
    float lightness = saturate(dot(lit.rgb, float3(0.30, 0.56, 0.14)));
    float3 panel = float3(0.80, 0.16, 0.075) + float3(0.62, 0.47, 0.35) * lightness;
    float3 edge = float3(1.00, 0.83, 0.72);
    float3 heated = lerp(panel, edge, smoothstep(0.20, 0.86, input.hit.y));
    return float4(lerp(lit.rgb, heated, mask * input.hit.x), lit.a);
}

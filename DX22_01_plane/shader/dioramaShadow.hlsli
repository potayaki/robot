Texture2D<float> ShadowMap : register(t5);
SamplerComparisonState ShadowSampler : register(s1);
cbuffer LightSpace : register(b7) { matrix LightViewProjection; };

float keyVisibility(float3 worldPosition) {
    float4 light = mul(float4(worldPosition, 1), LightViewProjection);
    if (light.w < 0.5) return 1;
    float2 uv = light.xy * float2(0.5, -0.5) + 0.5;
    float sum = 0;
    [unroll] for (int y = -2; y <= 2; ++y) {
        [unroll] for (int x = -2; x <= 2; ++x)
            sum += ShadowMap.SampleCmpLevelZero(ShadowSampler, uv + float2(x, y) * (1.6 / 1024), light.z - 0.0012);
    }
    return sum / 25;
}

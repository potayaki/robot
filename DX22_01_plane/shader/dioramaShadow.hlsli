Texture2D<float> ShadowMap : register(t5);
SamplerComparisonState ShadowSampler : register(s1);
cbuffer LightSpace : register(b7) { matrix LightViewProjection; };

// 展示台上の点を主光源から見た座標へ移し、その場所まで光が届く割合を返す。
float keyVisibility(float3 worldPosition) {
    float4 light = mul(float4(worldPosition, 1), LightViewProjection);
    if (light.w < 0.5) return 1;
    float2 uv = light.xy * float2(0.5, -0.5) + 0.5;

    // 影マップの周囲5×5点で深さを比較する。光が届いた割合を平均すると影の縁がなだらかになる。
    float sum = 0;
    [unroll] for (int y = -2; y <= 2; ++y) {
        [unroll] for (int x = -2; x <= 2; ++x)
            sum += ShadowMap.SampleCmpLevelZero(ShadowSampler, uv + float2(x, y) * (1.6 / 1024), light.z - 0.0012);
    }
    return sum / 25;
}

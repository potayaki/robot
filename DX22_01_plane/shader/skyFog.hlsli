cbuffer SkyFogBuffer : register(b8)
{
    float4 FogColorStart;
    float4 FogEnd;
};

float3 ApplySkyFog(float3 color, float3 viewPosition, float rangeOffset)
{
    // 空の設定を取得できず霧の距離が無効なら、その地点の色をそのまま返す。
    if (FogEnd.x <= FogColorStart.w) return color;

    // カメラからの距離が開始点を超えると霧を濃くする。rangeOffset の分だけ手前の景色は鮮明に残る。
    float fog = smoothstep(FogColorStart.w, FogEnd.x, length(viewPosition) - rangeOffset);
    return lerp(color, FogColorStart.rgb, fog);
}

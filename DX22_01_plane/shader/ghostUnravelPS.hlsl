float4 main(float4 position : SV_POSITION, float4 color : COLOR0, float4 localTime : TEXCOORD0) : SV_Target
{
    float3 p = localTime.xyz;
    float t = localTime.w;
    float h = p.y / 32.0 + 0.5;

    // 裾から上がる消滅の境界を二つの波で曲げる。水平に切れず、布がほどけるように見える。
    float fold = 0.094 * sin(p.x * 0.29 + p.z * 0.18 + h * 5.0)
               + 0.046 * sin(p.z * 0.46 - p.x * 0.17 - h * 8.0);
    float edge = h + fold - lerp(-0.19, 1.19, smoothstep(0.09, 0.92, t));
    clip(edge);

    // 消える直前の細い帯だけを白紫に光らせる。穴の内側は直前の clip で描画から外している。
    float rim = (1.0 - smoothstep(0.0, 0.125, edge)) * smoothstep(0.06, 0.22, t);
    float3 glow = lerp(float3(0.40, 0.21, 0.85), float3(0.84, 1.0, 1.0), rim * rim);
    color.rgb = lerp(color.rgb, glow, rim);
    return color;
}

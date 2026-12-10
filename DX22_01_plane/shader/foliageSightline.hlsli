#ifndef FOLIAGE_SIGHTLINE_INCLUDED
#define FOLIAGE_SIGHTLINE_INCLUDED
#include "meadowWind.hlsli"

// 草木を間引くのはカメラと機体の間だけ。機体より奥の葉や、機体がカメラの後ろにある場合は維持する。
bool OutsideFoliageSightline(float viewDepth)
{
    return FoliagePlayerView.w <= 0 || FoliagePlayerView.z <= 0 || viewDepth <= 0 || viewDepth >= FoliagePlayerView.z;
}

void DitherFoliage(float clear, float viewDepth, float2 pixelPosition)
{
    clear *= smoothstep(0, 0.5 * FoliagePlayerView.w, FoliagePlayerView.z - viewDepth);

    // 画面上の4×4画素に共通のしきい値を使う。葉が何枚重なっても同じ場所に穴が開き、機体が見える。
    static const uint bayer[16] = {
         0,  8,  2, 10,
        12,  4, 14,  6,
         3, 11,  1,  9,
        15,  7, 13,  5
    };
    uint2 cell = (uint2)pixelPosition & 3u;
    float threshold = (bayer[cell.y * 4 + cell.x] + 0.5) / 16.0;
    clip(threshold - clear);
}

void ClipFoliageSightline(float3 viewPosition, float2 pixelPosition)
{
    if (OutsideFoliageSightline(viewPosition.z)) return;
    float3 player = FoliagePlayerView.xyz;
    float radius = FoliagePlayerView.w;

    // カメラと機体の中心を結ぶ線分までの距離から、背の高い茂みをどれだけ透かすか決める。
    float t = saturate(dot(viewPosition, player) / dot(player, player));
    float3 offset = viewPosition - t * player;
    float clear = 1 - smoothstep(2.5 * radius, 4 * radius, length(offset));
    DitherFoliage(clear, viewPosition.z, pixelPosition);
}

void ClipGroundCoverSightline(float3 viewPosition, float2 pixelPosition)
{
    if (OutsideFoliageSightline(viewPosition.z)) return;
    float depthRatio = viewPosition.z / FoliagePlayerView.z;

    // 低い草は画面上の機体の輪郭に沿って間引く。奥行きに合わせて輪郭を縮め、機体の横の草は残す。
    float2 silhouetteRadius = float2(2.4, 1.4) * FoliagePlayerView.w * depthRatio;
    float2 offset = (viewPosition.xy - FoliagePlayerView.xy * depthRatio) / silhouetteRadius;
    float silhouetteClear = 1 - smoothstep(0.7, 1, length(offset));
    float lensClear = 1 - smoothstep(12, 28, length(viewPosition));
    DitherFoliage(max(silhouetteClear, lensClear), viewPosition.z, pixelPosition);
}
#endif

#ifndef FOLIAGE_SIGHTLINE_INCLUDED
#define FOLIAGE_SIGHTLINE_INCLUDED
#include "meadowWind.hlsli"

bool OutsideFoliageSightline(float viewDepth)
{
    return FoliagePlayerView.w <= 0 || FoliagePlayerView.z <= 0 || viewDepth <= 0 || viewDepth >= FoliagePlayerView.z;
}

void DitherFoliage(float clear, float viewDepth, float2 pixelPosition)
{
    clear *= smoothstep(0, 0.5 * FoliagePlayerView.w, FoliagePlayerView.z - viewDepth);
    // All overlapping surfaces use the same holes in the color and depth buffers.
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
    // Large bushes can wrap around the camera or the robot. Clear a corridor through them.
    float t = saturate(dot(viewPosition, player) / dot(player, player));
    float3 offset = viewPosition - t * player;
    float clear = 1 - smoothstep(2.5 * radius, 4 * radius, length(offset));
    DitherFoliage(clear, viewPosition.z, pixelPosition);
}

void ClipGroundCoverSightline(float3 viewPosition, float2 pixelPosition)
{
    if (OutsideFoliageSightline(viewPosition.z)) return;
    float depthRatio = viewPosition.z / FoliagePlayerView.z;
    // Scale the robot's silhouette to the leaf's depth so grass beside its image stays visible.
    float2 silhouetteRadius = float2(2.4, 1.4) * FoliagePlayerView.w * depthRatio;
    float2 offset = (viewPosition.xy - FoliagePlayerView.xy * depthRatio) / silhouetteRadius;
    float silhouetteClear = 1 - smoothstep(0.7, 1, length(offset));
    float lensClear = 1 - smoothstep(12, 28, length(viewPosition));
    DitherFoliage(max(silhouetteClear, lensClear), viewPosition.z, pixelPosition);
}
#endif

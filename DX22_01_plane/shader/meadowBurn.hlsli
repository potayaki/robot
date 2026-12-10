// The CPU and shader use the same grid origin and cell width. A zero timestamp means unburned.
static const int MeadowBurnMinX = -1288;
static const int MeadowBurnMinZ = -1448;
static const int MeadowBurnCell = 8;
#define MEADOW_BURN_DURATION 3.0f

#ifndef __cplusplus
Texture2D<float> MeadowIgnition : register(t8);

float2 MeadowBurnGrid(float2 worldXZ)
{
    return (worldXZ - float2(MeadowBurnMinX, MeadowBurnMinZ)) / MeadowBurnCell;
}

float MeadowBurnAt(int2 cell)
{
    float stamp = MeadowIgnition.Load(int3(cell, 0));
    return stamp == 0 ? 0 : saturate((WindClock.y - stamp) / MEADOW_BURN_DURATION);
}

float MeadowGroundBurn(float2 worldXZ)
{
    // Adjacent cells can ignite at different times. Blend their burn amounts after sampling each cell.
    float2 grid = MeadowBurnGrid(worldXZ) - 0.5;
    int2 cell = (int2)floor(grid);
    float2 f = smoothstep(0, 1, frac(grid));
    return lerp(lerp(MeadowBurnAt(cell), MeadowBurnAt(cell + int2(1, 0)), f.x),
                lerp(MeadowBurnAt(cell + int2(0, 1)), MeadowBurnAt(cell + int2(1, 1)), f.x), f.y);
}
#endif

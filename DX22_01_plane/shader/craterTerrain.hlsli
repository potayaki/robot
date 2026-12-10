#ifndef CRATER_TERRAIN_INCLUDED
#define CRATER_TERRAIN_INCLUDED
#include "meadowWind.hlsli"

Texture2D<float> CraterHeights : register(t9);

// 草の根元など、地形の頂点の間にある位置でクレーターによる高さの変化を求める。
float CraterOffsetAt(float2 worldXZ)
{
    float offset = 0;
    [branch] if (CraterGrid.w > 0) {
        float2 grid = (worldXZ - CraterGrid.xy) / CraterGrid.z;
        int2 cell = (int2)floor(grid);
        float2 f = frac(grid);
        float right = CraterHeights.Load(int3(cell + int2(1, 0), 0));
        float back = CraterHeights.Load(int3(cell + int2(0, 1), 0));

        // 地面の四角い区画は対角線で二分されている。点が乗る三角形の3頂点で高さを補間する。
        if (f.x + f.y <= 1) {
            float front = CraterHeights.Load(int3(cell, 0));
            offset = front + dot(f, float2(right, back) - front);
        } else {
            float farCorner = CraterHeights.Load(int3(cell + 1, 0));
            offset = farCorner + dot(f - 1, farCorner - float2(back, right));
        }
    }
    return offset;
}
#endif

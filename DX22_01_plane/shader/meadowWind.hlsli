#ifndef MEADOW_WIND_INCLUDED
#define MEADOW_WIND_INCLUDED
cbuffer MeadowWindBuffer : register(b10)
{
    float4 WindClock;
    float4 CraterGrid; // 格子の原点 XZ、点の間隔、有効フラグ。
    float4 FoliagePlayerView; // カメラから見た機体の中心と当たり判定の半径。半径0で葉の間引きを止める。
};

static const float2 WindAlong = float2(0.894427, 0.447214);
static const float2 WindAcross = float2(-0.447214, 0.894427);

// 64秒で一周する位相を風の計算に共用する。整数倍の波を使うので時刻が折り返しても風向きは跳ばない。
float MeadowPhase()
{
    return frac(WindClock.x / 64.0) * 6.2831853;
}

// 風向きに沿って速さの違う二つの波を走らせる。草と地面で同じ位置・時刻を使うと風の強い帯が揃う。
float MeadowGust(float2 worldXZ, float phase)
{
    float along = dot(worldXZ, WindAlong);
    float across = dot(worldXZ, WindAcross);
    float front = sin(along * 0.016 - 9 * phase + 0.95 * sin(across * 0.012 + 2 * phase));
    float wake = sin(along * 0.027 - 13 * phase + 0.70 * sin(across * 0.019 - 3 * phase));
    return smoothstep(-0.85, 0.85, front * 0.73 + wake * 0.27);
}

// 全体が風下に倒れる動きに、葉ごとに位相をずらした小さな横揺れを重ねる。
float2 MeadowLean(float2 worldXZ, float phase, float gust, float seed)
{
    float flutter = sin(dot(worldXZ, float2(0.071, 0.046)) - 23 * phase + seed * 6.2831853);
    return WindAlong * (0.09 + 0.47 * gust) + WindAcross * (0.04 + 0.09 * gust) * flutter;
}
#endif

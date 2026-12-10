cbuffer SkyBuffer : register(b7)
{
    float4 RayRight;
    float4 RayUp;
    float4 RayForward;
    float4 TintA;
    float4 TintB;
    float4 SkyParameters; // 空の切り替えの進行度、明るさ、前後のパノラマの回転角。
};

Texture2D PreviousSky : register(t0);
Texture2D CurrentSky : register(t1);
SamplerState SkySampler : register(s0);

float3 ReadSky(Texture2D panorama, float3 direction, float rotation, float4 tint)
{
    float s, c;
    sincos(rotation, s, c);

    // 空の画像を回転させた分だけ視線を逆向きに回し、その経度と緯度をパノラマ画像の位置に直す。
    float3 d = float3(c * direction.x - s * direction.z, direction.y,
                     s * direction.x + c * direction.z);
    float2 uv = float2(0.5 - atan2(d.z, d.x) / 6.28318530718,
                       acos(clamp(d.y, -1.0, 1.0)) / 3.14159265359);

    // 左右の継ぎ目では UV が1から0へ戻る。微分の整数分を除き、そこだけ大きくぼけるのを防ぐ。
    float2 dx = ddx(uv);
    float2 dy = ddy(uv);
    dx.x -= round(dx.x);
    dy.x -= round(dy.x);
    float3 color = panorama.SampleGrad(SkySampler, uv, dx, dy).rgb;
    float gray = dot(color, float3(0.2126, 0.7152, 0.0722));
    return lerp(gray.xxx, color, tint.w) * tint.rgb;
}

float4 main(float4 position : SV_POSITION, float3 direction : TEXCOORD0) : SV_Target
{
    direction = normalize(direction);

    // 切り替え前後の空を同じ視線で読み、指定された進行度で混ぜると空の色が連続して変わる。
    float3 a = ReadSky(PreviousSky, direction, SkyParameters.z, TintA);
    float3 b = ReadSky(CurrentSky, direction, SkyParameters.w, TintB);
    return float4(saturate(lerp(a, b, SkyParameters.x) * SkyParameters.y), 1);
}

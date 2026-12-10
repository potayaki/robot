// 空は画面を覆う三角形で描く。カメラの位置を使わないため、歩いても遠くの空はずれない。
cbuffer SkyBuffer : register(b7)
{
    float4 RayRight;
    float4 RayUp;
    float4 RayForward;
    float4 TintA;
    float4 TintB;
    float4 SkyParameters;
};

struct SKY_OUT
{
    float4 position : SV_POSITION;
    float3 direction : TEXCOORD0;
};

SKY_OUT main(float3 position : POSITION0)
{
    SKY_OUT output;
    output.position = float4(position.xy, 1, 1);

    // 三角形上の横・縦の位置でカメラの右・上の向きを足し、各画素が空を見上げる方向を作る。
    output.direction = RayForward.xyz + position.x * RayRight.xyz + position.y * RayUp.xyz;
    return output;
}

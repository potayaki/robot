cbuffer WorldBuffer : register(b0) {
    matrix World;
}
cbuffer ViewBuffer : register(b1) {
    matrix View;
}
cbuffer ProjectionBuffer : register(b2) {
    matrix Projection;
}

struct VS_IN {
    float4 pos : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
};

struct VS_OUT {
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
};

VS_OUT main(VS_IN input) {
    VS_OUT output;

    // 現在の描画では UV の両端を画面の両端へ写す。下の worldPos も UV から作り、格子の計算に渡す。
    output.pos = float4(input.uv * 2.0f - 1.0f, 0.0f, 1.0f);
    output.uv = input.uv;
    output.worldPos = float3(input.uv * 20.0f, 0.0f); // グリッドが見えるよう適当な値を入れる

    return output;
}

// モデルを置く位置、カメラの向き、画面への投影を別々の行列で受け取る。b0～b2 は CPU が設定する番号。
cbuffer WorldBuffer : register(b0)
{
	matrix World;
}
cbuffer ViewBuffer : register(b1)
{
	matrix View;
}
cbuffer ProjectionBuffer : register(b2)
{
	matrix Projection;
}

// モデルの各頂点から受け取るデータ。位置や法線のほか、色とテクスチャ上の位置を含む。
struct VS_IN
{
    float4 pos : POSITION0;
	float4 nrm : NORMAL0;
    float4 col : COLOR0;
    float2 tex : TEXCOORD0;
};

// 頂点を投影したあと、三角形の内側で補間した色と UV をピクセルシェーダーに渡す。
struct PS_IN
{
	float4 pos : SV_POSITION;
	float4 col : COLOR0;
	float2 tex : TEXCOORD0;
};

struct LIGHT {
    bool Enable;
    bool3 Dummy;
    float4 Direction;
    float4 Diffuse;
    float4 Ambient;
	
};

cbuffer LightBuffer : register(b3) {
    LIGHT light;
}

// 描くモデルに合わせて切り替える材質。光の反射、自己発光、テクスチャの有無を指定する。
struct Material {
    float4 Ambient;
    float4 Diffuse;
    float4 Specular;
    float4 Emission;
    float Shininess;
    bool TextureEnable;
    bool2 Dummy;
};

cbuffer MaterialBuffer : register(b4) {
    Material material;
}

cbuffer TexutreBuffer : register(b5) {
    matrix matrixTex;
}
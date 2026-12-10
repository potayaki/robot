#include "common.hlsl"

PS_IN main(in VS_IN input)
{
    PS_IN output;

    matrix wvp;
    wvp = mul(World, View);
    wvp = mul(wvp, Projection);

    output.pos = mul(input.pos, wvp);

    //UV座標を移動させる
    float4 uv;
    uv.xy = input.tex;  //行列掛け算のためfloat4型に移す
    uv.z = 0.0f;
    uv.w = 1.0f;

    // UV を4成分の座標にしてから変換するので、画像だけをずらしても頂点の画面位置は変わらない。
    uv = mul(uv, matrixTex);
    output.tex = uv.xy;//掛け算の結果を送信用変数にセット

    // 頂点色は照明で暗くせずに渡す。ピクセル側で画像の色と透明度に掛ける。
    output.col = input.col;

    return output;
}


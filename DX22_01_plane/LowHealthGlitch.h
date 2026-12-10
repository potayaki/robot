/// @file LowHealthGlitch.h
/// @brief 低HP時の画面ノイズ演出と、描画結果の取り込み。

#pragma once
#include "Renderer.h"
#include <wrl/client.h>

class LowHealthGlitch {
    template <class T> using Ptr = Microsoft::WRL::ComPtr<T>;

    /// 画面演出用の頂点シェーダー。
    Ptr<ID3D11VertexShader> m_vs;

    /// 画面演出用のピクセルシェーダー。
    Ptr<ID3D11PixelShader> m_ps;

    /// 画面演出の強さや時間をGPUへ渡す定数バッファ。
    Ptr<ID3D11Buffer> m_constants;

    /// テクスチャを拡大縮小するときの参照方法。
    Ptr<ID3D11SamplerState> m_sampler;

    /// 画面演出のポリゴンを描画する設定。
    Ptr<ID3D11RasterizerState> m_raster;

    /// 画面演出の入力に使用する描画結果のコピー。
    Ptr<ID3D11Texture2D> m_capture;

    /// コピーした画面をシェーダーから参照するためのビュー。
    Ptr<ID3D11ShaderResourceView> m_view;

    /// ノイズを初めて描く際に、画面全体に使うシェーダーと定数バッファを用意する。
    bool Init();

public:

    /// strength はノイズの強さ、time は乱れの発生時刻を決める時計。描画済みの画面を入力として使う。
    void Draw(float strength, float time);
};

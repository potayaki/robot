/// @file Texture.h
/// @brief 画像の読込、ミップマップ生成、シェーダーへの設定。

#pragma once

#include <d3d11.h>
#include <string>
#include <wrl/client.h> // ComPtrの定義を含むヘッダファイル
#include <filesystem>

using Microsoft::WRL::ComPtr;

//-----------------------------------------------------------------------------
//Textureクラス
//-----------------------------------------------------------------------------
class Texture {
    /// ファイル名
    std::string m_texname{};
    /// シェーダーリソースビュー
    ComPtr<ID3D11ShaderResourceView> m_srv{};

    /// 幅
    int m_width;
    /// 高さ
    int m_height;
    /// BPP
    int m_bpp;

public:
    // ディスクの画像は Load、読み込み済みの画像データは LoadFromFemory に渡す。
    bool Load(const std::string& filename);
    bool LoadFromFemory(const unsigned char* data, int len);

    // SetGPU を呼ぶと、その後の描画でこの画像をピクセルシェーダーから参照できる。
    void SetGPU();

    /// 読み込んだ画像の縦横比（幅 / 高さ）。未読込なら0。
    float GetAspectRatio() const {
        return m_srv ? static_cast<float>(m_width) / m_height : 0.0f;
    }

    // 空の切替時に2枚の画像を同時に参照するための読み取り専用ビュー。
    ID3D11ShaderResourceView* GetShaderResourceView() const {
        return m_srv.Get();
    }
};

/// @file VertexBuffer.h
/// @brief 任意の頂点型に対応するDirect3D頂点バッファ。

#pragma once
#include <vector>
#include <wrl/client.h>
#include "renderer.h"

using Microsoft::WRL::ComPtr;

//-----------------------------------------------------------------------------
//VertexBufferクラス
//-----------------------------------------------------------------------------
template <typename T> class VertexBuffer {
    /// 描画頂点を保持するGPUバッファ。
    ComPtr<ID3D11Buffer> m_vertexBuffer;

public:
    void Create(const std::vector<T>& vertices) {
        // デバイス取得
        ID3D11Device* device = nullptr;
        device = Renderer::GetDevice();
        assert(device); //deviceは存在することを確認

        // 頂点バッファ作成
        bool sts =
            Renderer::CreateVertexBufferWrite(sizeof(T), // 1頂点当たりバイト数
                                              (unsigned int)vertices.size(), // 頂点数
                                              (void*)vertices.data(), // 頂点データ格納メモリ先頭アドレス
                                              &m_vertexBuffer); // 頂点バッファ

        assert(sts == true); //結果を確認
    }

    // GPUにセット
    void SetGPU() {
        // デバイスコンテキスト取得
        ID3D11DeviceContext* devicecontext = nullptr;
        devicecontext = Renderer::GetDeviceContext();

        // GPU が次の頂点へ進む幅は頂点型 T の大きさ。データの先頭から読むため開始位置は 0。
        unsigned int stride = sizeof(T);
        unsigned offset = 0;
        devicecontext->IASetVertexBuffers(0, 1, m_vertexBuffer.GetAddressOf(), &stride, &offset);
    }

    // 頂点バッファを書き換える
    void Modify(const std::vector<T>& vertices) {
        // 全頂点を入れ替えるので WRITE_DISCARD で書き込み先を取得し、コピー後に GPU に返す。
        D3D11_MAPPED_SUBRESOURCE msr;
        HRESULT hr =
            Renderer::GetDeviceContext()->Map(m_vertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &msr);

        if (SUCCEEDED(hr)) {
            memcpy(msr.pData, vertices.data(), vertices.size() * sizeof(T));
            Renderer::GetDeviceContext()->Unmap(m_vertexBuffer.Get(), 0);
        }
    }
};

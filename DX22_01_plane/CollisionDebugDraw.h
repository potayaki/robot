/// @file CollisionDebugDraw.h
/// @brief 当たり判定をテクスチャなしの線で表示するデバッグ描画。

#pragma once
#ifdef _DEBUG
#include "Collision.h"
#include "Camera.h"
#include "Shader.h"
#include "VertexBuffer.h"

// 判定の中心・半径をそのまま表示するための、テクスチャを使わないデバッグ描画。
class CollisionDebugDraw {
public:
    struct Marker {
        /// ワールド座標の中心と半径。
        Collision::Sphere bounds;
        /// 描画色。RGBAの各成分を保持する。
        DirectX::SimpleMath::Color color;
        /// 水平距離で判定する範囲は、XZ平面の円だけで示す。
        bool horizontalOnly = false;
    };

    /// 球の輪郭を三方向から示す円の頂点と、線用の描画設定を準備する。
    void Init();

    /// 指定した中心・半径・色で、各マーカーの当たり判定をゲーム画面に重ねる。
    void Draw(Camera* camera, const std::vector<Marker>& markers);

    /// 判定球の線と専用の描画設定を解放し、再初期化まで描画を停止する。
    void Uninit();

private:
    /// このオブジェクトの描画に使用するシェーダー。
    Shader m_shader;
    /// 描画頂点を保持するGPUバッファ。
    VertexBuffer<VERTEX_3D> m_vertices;
    /// 色や材質の情報をGPUへ渡す定数バッファ。
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_materialBuffer;
    /// 深度テストと深度書き込みの設定。
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depth;
    /// カリングや塗りつぶし方法を指定する描画設定。
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_rasterizer;
    /// 必要な描画資源の準備が完了しているか。
    bool m_ready = false;
};
#endif

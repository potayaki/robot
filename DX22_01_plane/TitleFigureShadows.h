#pragma once
#include "Renderer.h"
#include <functional>
#include <wrl/client.h>

// 固定照明から台座上のフィギュアを描き、足元と空中の敵の投影影を作る。
class TitleFigureShadows {
public:
    /// 台座の表示倍率に合わせ、照明から見た影の範囲も同じ比率で広げる。
    bool Init(float displayScale = 1.0f);

    // フィギュアを照明から描いて深度を記録する。何を描くかは drawCasters で指定する。
    void Capture(const std::function<void()>& drawCasters);

    // 台座を描く直前に深度マップを渡し、描画が終わったら接続を外す。
    void BindGround() const;
    void UnbindGround() const;

private:
    DirectX::SimpleMath::Matrix m_view, m_projection;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_depth;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_map;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_lightMatrix;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_comparison;
    bool m_ready = false;
};

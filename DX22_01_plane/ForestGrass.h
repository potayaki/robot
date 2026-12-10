/// @brief 森の草の葉を、カメラに近い区画ごとにインスタンス描画する。

#pragma once
#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <vector>

// 草地を区画に分ける原点と幅をシェーダーと共有し、CPU が記録した着火位置に焼け跡を描く。
#include "shader/meadowBurn.hlsli"

class Camera;
class ForestCraterField;

class ForestGrass {
    struct Tile {
        /// 風で揺れる葉先まで含む境界球のワールド中心。
        DirectX::SimpleMath::Vector3 center;

        /// 境界球の半径（ワールド単位）。
        float radius;

        /// この区画の先頭インスタンス。
        UINT first;

        /// この区画にある葉の枚数。
        UINT count;
    };

    /// 空の区画を除いた描画範囲。一つの頂点バッファを全区画で共有する。
    std::vector<Tile> m_tiles;

    /// 各葉の根元・寸法・向きを一度だけ転送するバッファ。
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_instances;

    /// インスタンスと頂点番号から葉の曲面を作るシェーダー。
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;

    /// 葉の陰影を描くシェーダー。
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;

    /// 根元と形状の2属性を持つインスタンスの入力形式。
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_layout;

    /// 薄い葉の裏面も描画する。
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_rasterizer;

    /// 各セルの草の根を1点保存したワールド座標。
    std::vector<DirectX::SimpleMath::Vector3> m_fuelRoots;

    /// 各セルの初回の着火時刻（ゲーム秒＋1）。未着火は0。
    std::vector<float> m_ignition;

    /// 着火時刻を草と地面のシェーダーに渡すテクスチャ。
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_burnTexture;

    /// 葉の頂点と地面のピクセルで同じ着火時刻を読むビュー。
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_burnView;

    /// 次にGPUへ転送するセルの範囲。空ならbackが0。
    D3D11_BOX m_dirty{};

    /// 最初の着火以降だけ、マップを描画時にサンプルする。
    bool m_hasIgnited = false;

    /// 焼け具合を進行させる、プレイ開始からのゲーム秒。
    double m_burnSeconds = 0;

public:
    /// 草が燃え尽きるまでのゲーム秒。消火までの炎の描画にも使う。
    static constexpr float BurnDuration = MEADOW_BURN_DURATION;
    bool Init();

    /// 実在する草や草花の根を燃えるセルとして登録する。
    void RegisterFuel(const DirectX::SimpleMath::Vector3& feet);

    /// 現在の地表で爆風に触れた草を着火し、炎を置く株の変形前の根元を返す。
    bool Ignite(const DirectX::SimpleMath::Vector3& center, float radius,
                std::vector<DirectX::SimpleMath::Vector3>& fireFeet, const ForestCraterField* craters = nullptr);

    // 着火したセルは時刻を保持している。ここで進めた時計との差が、各セルの燃焼時間になる。
    void AdvanceBurn(float seconds) {
        m_burnSeconds += seconds;
    }

    float BurnClock() const {
        return static_cast<float>(m_burnSeconds + 1);
    }

    float BurnFraction(const DirectX::SimpleMath::Vector3& feet) const;
    ID3D11ShaderResourceView* PrepareBurnMap();
    void Draw(Camera* camera) const;
};

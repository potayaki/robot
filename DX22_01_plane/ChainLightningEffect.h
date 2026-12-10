/// @brief 一回の命中列を、敵の表面を伝う放電と枝分かれする電弧で描く。
#pragma once
#include "Object.h"
#include "Renderer.h"
#include <cstdint>
#include <vector>

class ChainLightningEffect : public Object {
public:
    struct Hit {
        /// 最後に確認した敵のワールド座標の当たり判定。撃破後も着弾位置を保つ。
        Collision::Sphere sphere;
        /// 敵インスタンスの識別子。0は追従しない。
        std::uint64_t trackingId{};
    };

    // 命中した順に hits を渡すと、始点から一体ずつ雷が飛び移る。
    void Start(const DirectX::SimpleMath::Vector3& origin, std::vector<Hit> hits);
    void Init() override;
    void Update() override;
    void Draw(Camera* camera) override;
    void Uninit() override;

private:

    // 追跡できる相手はその場の位置に合わせ直し、消えた敵の接点には最後の位置を使う。
    static void RefreshTargets(std::vector<Hit>& hits);
    /// 発動時に記録した機体側の放電開始点（ワールド座標）。
    DirectX::SimpleMath::Vector3 m_origin{};
    /// 実際にダメージを与えた順に並べた今回の命中先。
    std::vector<Hit> m_hits;
    /// 同じ放電中は枝の向きを保ち、次の発動で形を変える乱数の種。
    std::uint32_t m_seed = 0;
    /// 発動からのゲーム内経過秒数。
    float m_age = 0;
    /// そのフレームの電弧と着弾光をまとめるワールド座標の頂点列。
    std::vector<VERTEX_3D> m_vertices;
    /// 放電中だけ書き換える共有頂点バッファ。
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_buffer;
    /// 折れ曲がるリボンの両面を描く設定。
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_rasterizer;
    /// 頂点バッファに収まる頂点数。
    size_t m_capacity = 0;
};

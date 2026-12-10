/// @file Ground.h
/// @brief 地形グリッドの作成とテクスチャ付きの地面描画。

#pragma once
#include "VertexBuffer.h"
#include "IndexBuffer.h"
#include "Camera.h"
#include "Shader.h"
#include "Texture.h"
#include "Object.h"
#include "Material.h"
#include "ForestCraterField.h"
#include <optional>

//-----------------------------------------------------------------------------
//Groundクラス　床
//-----------------------------------------------------------------------------
class Ground : public Object {
    // 頂点データ
    /// 描画に使用する頂点の配列。
    std::vector<VERTEX_3D> m_vertices;

    //インデックスデータ
    /// 三角形を構成する頂点番号の配列。
    std::vector<unsigned int> m_indices;

    // 描画の為の情報（メッシュに関わる情報）
    /// インデックスバッファ
    IndexBuffer m_indexBuffer;

    /// 頂点バッファ
    VertexBuffer<VERTEX_3D> m_vertexBuffer;

    // 描画の為の情報（見た目に関わる部分）

    /// モデルやUIの表示に使用するテクスチャ。
    Texture m_texture;

    /// 描画時に使用する色・反射・テクスチャ有効状態。
    std::unique_ptr<Material> m_material;

    /// 地形グリッドのX方向の分割数。
    int m_sizeX = 0;

    /// 地形グリッドのZ方向の分割数。
    int m_sizeZ = 0;

    /// 森ステージの地表メッシュを使い、同じ地形から接地高さを求める。
    bool m_forestSurface = false;
    ForestCraterField m_craters;

public:
    void UseForestSurface() {
        m_forestSurface = true;
    }
    bool CarveCrater(const DirectX::SimpleMath::Vector3& impact, float radius) {
        return m_forestSurface && m_craters.Carve(impact, radius);
    }

    // 弾痕だけの変位を返す。地形そのものの起伏を含む高さが必要なときは HeightAt を使う。
    float CraterOffsetAt(float x, float z) const { return m_craters.SampleAt(x, z).offset; }
    const ForestCraterField& Craters() const { return m_craters; }
    ForestCraterField& Craters() { return m_craters; }

    /// 現在のシーンにある床。まだ生成されていなければnullptr。
    static Ground* Current();

    /// 指定したワールドXZ座標での地表のワールドY座標。
    float HeightAt(float x, float z) const;

    /// 指定したワールドXZ座標での地表の上向き単位法線。
    DirectX::SimpleMath::Vector3 NormalAt(float x, float z) const;

    /// 地表に初めて触れる線分上の比率。clearanceは地表から確保する高さ。
    std::optional<float> FirstHit(const DirectX::SimpleMath::Vector3& from,
                                  const DirectX::SimpleMath::Vector3& to, float clearance = 0) const;

    /// 前のクレーターを消し、平らな床の頂点・材質と描画バッファを用意する。
    void Init() override;

    /// 地表には時間で進む動作がないため、毎フレームの更新は空。
    void Update() override;

    /// 通常は床の四角形を描く。森の地表は森ステージ側で描画する。
    void Draw(Camera* cam) override;

    /// このプレイで地形に付いたクレーターの変位を破棄する。
    void Uninit() override;

    std::vector<VERTEX_3D> GetVertices();
};

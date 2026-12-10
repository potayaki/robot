/// @file TestCube.h
/// @brief 単純な立方体モデルの頂点作成と描画。

#pragma once

#include "VertexBuffer.h"
#include "IndexBuffer.h"
#include "Texture.h"
#include "Object.h"
#include "string"
#include <memory>
#include "Material.h"

class EnemyTint;

//-----------------------------------------------------------------------------
// 簡易ドローンの部品としても使う立方体。六つの面に色とテクスチャを貼れる。
//-----------------------------------------------------------------------------
class TestCube : public Object {
private:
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

    /// モデルやUIの表示に使用するテクスチャ。
    Texture m_texture;

    /// マテリアル情報
    std::unique_ptr<Material> m_material;

public:
    /// 面ごとに頂点と UV を決め、立方体を描くためのバッファを作る。
    void Init() override;
    /// 立方体自身は動かない。部品として使う側から姿勢を指定する。
    void Update() override;
    /// 通常の材質で立方体を描く。被弾色を使う場合は下の引数付きの Draw を使う。
    void Draw(Camera* cam) override;

    /// 簡易ドローンの部品を、一時的な被弾色で描画する。
    void Draw(Camera* cam, const std::shared_ptr<EnemyTint>& tintResources, float hitFlash);
    /// 複数の部品に共通のバンク・落下を適用したワールド姿勢で描く。
    void DrawWorld(Camera* cam, DirectX::SimpleMath::Matrix world,
                   const std::shared_ptr<EnemyTint>& tintResources, float hitFlash);
    /// 描画資源はメンバーが所有するため、終了時にここで行う処理はない。
    void Uninit() override;
    void SetMaterial(DirectX::SimpleMath::Color col);
    void SetTexture(std::string texture);
};

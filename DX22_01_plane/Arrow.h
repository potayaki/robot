/// @file Arrow.h
/// @brief ゴルフ操作で方向と強さを示す矢印モデル。

#pragma once
#include "Object.h"
#include "Texture.h"
#include "MeshRenderer.h"
#include "StaticMesh.h"
#include "utility.h"
#include "Material.h"

//-----------------------------------------------------------------------------
// Arrowクラス
//-----------------------------------------------------------------------------
class Arrow : public Object {
private:
    // 描画の為の情報（メッシュに関わる情報）
    /// 頂点バッファ・インデックスバッファ・インデックス数
    MeshRenderer m_meshRenderer;

    // 描画の為の情報（見た目に関わる部分）
    /// サブセットごとの色と反射特性を保持する材質一覧。
    std::vector<std::unique_ptr<Material>> m_materials;
    /// 材質ごとに分けた描画範囲と使用するインデックスの情報。
    std::vector<SUBSET> m_subsets;
    /// テクスチャ
    std::vector<std::unique_ptr<Texture>> m_textures;

    // 方向を決めてからパワーを決める。現在の段階によって Update が動かす値が変わる。
    /// 0:非表示・1:方向選択・2:パワー選択
    int m_state = 0;

public:
    /// 矢印のメッシュ、材質とテクスチャを読み込み、ボールに重ねる大きさを決める。
    void Init();

    /// 方向選択では向きを、パワー選択では長さを変える。
    void Update();

    /// 選択中の向きと長さを矢印のモデルに反映する。
    void Draw(Camera* cam);

    void Uninit();

    // 状態の設定
    void SetState(int s);

    // 決定した矢印の向きと長さを、ショットで使う一つのベクトルに変換する。
    DirectX::SimpleMath::Vector3 GetVector();
};

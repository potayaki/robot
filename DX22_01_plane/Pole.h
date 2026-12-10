/// @file Pole.h
/// @brief ゴルフの目標を示すポールモデル。

#pragma once
#include "Object.h"
#include "Texture.h"
#include "MeshRenderer.h"
#include "StaticMesh.h"
#include "utility.h"
#include "Material.h"

//-----------------------------------------------------------------------------
// Poleクラス
//-----------------------------------------------------------------------------
class Pole : public Object {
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

    /// 0:非表示・1:方向選択・2:パワー選択
    int m_state = 0;

public:
    /// 旗の付いたポールのモデルを読み込み、各部に割り当てる材質を作る。
    void Init();

    /// 設置後は自動で動かない。位置を変えるときは SetPosition が地面の高さを調べる。
    void Update();

    /// ポールの拡大・回転・位置を反映し、各部に対応した材質と画像を使って描く。
    void Draw(Camera* cam);

    /// 終了時の呼び出し口。現在のポールにはここで行う個別処理はない。
    void Uninit();

    // 位置の設定
    // X と Z は設置場所。地面と交わる位置を調べ、棒の根元をその高さに合わせる。
    void SetPosition(float x, float y, float z);
    void SetPosition(DirectX::SimpleMath::Vector3 pos);
};

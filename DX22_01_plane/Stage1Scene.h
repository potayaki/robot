/// @file Stage1Scene.h
/// @brief ステージの地形、敵、UI、照準画像の初期配置。

#pragma once
#include "Scene.h"
#include "Object.h"
#include "Texture.h"
#include "Texture2D.h"

class CPlayer;

// 森でのプレイを開始するときに必要なオブジェクトと照準を用意するシーン。
class Stage1Scene : public Scene {
private:
    /// このシーンのオブジェクト
    std::vector<Object*> m_mySceneObjects;

    /// 点と枠の切替時だけ画像を読み直す。
    int m_bulletCrosshairRank = 0;
    /// 現在の通常弾レベルとマウス位置に合わせ、大小の照準を更新する。
    void UpdateCrosshairs(int rank);
    /// 次の発射先と追尾中の敵の中心にロックオンマーカーを描画する。
    void DrawMissileLocks(const Camera& camera, const CPlayer& player) const;

    /// 敵に重ねるマーカーの中央画像。全対象で共有する。
    Texture m_lockOnTexture;

    /// 弾のクロスヘアのテクスチャ
    Texture2D* m_bulletCrosshair = nullptr;
    /// ミサイルのクロスヘアのテクスチャ
    Texture2D* m_missileCrosshair = nullptr;

    /// 森の地形と自機を配置し、敵の出現管理・武器・画面表示を登録する。
    void Init(); // 初期化
    /// ステージのオブジェクトを破棄し、プレゼントやパーティクルの共有資源を解放する。
    void Uninit(); // 終了処理

public:
    Stage1Scene(); // コンストラクタ
    ~Stage1Scene(); // デストラクタ
    /// 照準は Draw で更新するため、停止中にもデバッグ変更を表示できる。
    void Update(); // 更新
    /// 自機の強化に合った照準を選び、ミサイルが狙う敵にマーカーを重ねる。
    void Draw(Camera* cam) override;
};

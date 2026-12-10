/// @file Scene.h
/// @brief ゲームシーンの初期化・更新・描画・終了の共通インターフェース。

#pragma once
#include <memory>
#include <optional>
#include "Camera.h"

// Game は現在の画面を Scene 経由で更新し、3D の描画と画面上の UI を順に呼び出す。
class Scene {
public:
    Scene(); // コンストラクタ
    virtual ~Scene(); // デストラクタ(virtualが必要)

    /// 展示用の画面は背景色を指定できる。指定のないゲーム画面には昼夜の空を描く。
    virtual std::optional<DirectX::SimpleMath::Color> GetBackgroundColor() const {
        return std::nullopt;
    }

    /// ゲーム内の時間を一段階進める。画面ごとの入力や演出は派生クラスで更新する。
    virtual void Update() = 0; // 更新（純粋仮想関数）

    /// 3D の表示が必要な画面で実装する。cam はそのフレームに使うカメラ。
    virtual void Draw(Camera* cam){};

    /// ImGuiのフレーム開始後に画面のボタン・結果を描画する。
    virtual void DrawUI() {}
};

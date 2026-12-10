/// @brief 死亡時の記録とゲームオーバー画面。

#pragma once
#include "Scene.h"
#include "BossCatalog.h"

class LowHealthGlitch;
class PlayerRobotModel;

// 死亡時点の数字をコピーして持つ。結果画面は戦闘シーンを片付けた後でもこの記録を表示できる。
struct RunResult {
    /// 生存時間（秒）。停止中と死亡演出の時間は含めない。
    double survivalSeconds = 0.0;

    /// このプレイで倒した敵の数。
    int kills = 0;

    /// 死亡時の到達レベル。
    int level = 1;

    /// このプレイで1回以上倒したボスの種類数。
    int defeatedBossTypes = 0;

    /// 実装済みのボスの全種類数。
    static constexpr int TotalBossTypes = BossTypeCount;
};

class ResultScene : public Scene {
private:
    /// シーンを破棄しても変化しない死亡時の記録。
    RunResult m_result;
    struct Display;

    /// 台座に接地させた残骸と、その姿勢から焼いた影。
    std::unique_ptr<Display> m_display;

    /// 撃破前から使っているノイズ描画器。Gameが所有する。
    LowHealthGlitch& m_glitch;

    /// 撃破演出最終フレームのノイズ時計（秒）。
    float m_glitchStartTime;

    /// 結果画面に入ってからの秒数。
    float m_elapsed = 0.0f;

public:
    ResultScene(const RunResult& result, std::unique_ptr<PlayerRobotModel> wreckage, LowHealthGlitch& glitch,
                float glitchStartTime);
    ~ResultScene() override;

    std::optional<DirectX::SimpleMath::Color> GetBackgroundColor() const override {
        return DirectX::SimpleMath::Color(0.043f, 0.071f, 0.082f, 1.0f);
    }

    void Update() override;
    void Draw(Camera* cam) override;
    void DrawUI() override;
};

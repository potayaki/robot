/// @file CSpanner.h
/// @brief 回復スパナの出現、浮遊表示、取得時のHP回復。

#pragma once
#include "TestModel.h"

class CPlayer;

// Enemy drop: repairs the robot when collected.
class CSpanner : public Object {
public:
    // Drop chance for every enemy defeat, in percent. 0 = never, 100 = always.
    /// 敵撃破時に回復スパナが出現する確率（パーセント）。
    inline static int m_spawnChancePercent = 3;
    /// 拾ったときに最大HPの何パーセントを回復するか。
    int m_healPercent = 25;
    /// 回復スパナの基本倍率。脈動による拡縮を掛ける前の大きさ。
    float m_baseScale = 5.0f;
    /// 回復アイテムの脈動による拡縮の振幅。
    float m_pulseAmount = 0.20f;
    /// 回復スパナの回転速度（ラジアン/秒）。
    float m_rotationSpeed = 2.0f;

    ~CSpanner() override {
        Uninit();
    }

    /// モデルと同時出現数を確かめ、このスパナをステージ上の個数に加える。
    void Init() override;

    /// 自機が近づき、HP を回復できる場合にスパナを消費する。
    void Update() override;

    /// 回復アイテムを見つけやすいよう、浮遊と拡縮をモデルに反映する。
    void Draw(Camera* camera) override;

    /// 登録済みのスパナを出現数から一度だけ引き、次に置ける数を戻す。
    void Uninit() override;
    static void LoadResource();
    static void UnloadResource();
#ifdef _DEBUG
    /// 実プレイのドロップ率を調整し、回復確認用のスパナを自機の近くに置く。
    static void DrawDebugUI(CPlayer& player);
#endif

    Collision::Sphere GetCollisionSphere() override {
        return {m_position, m_pickupRadius};
    }

private:
    /// 浮遊と拡大縮小を一周させる時間（秒）。
    float m_bobPeriod = 1.2f;

    /// 取得判定の位置から浮かせる標準の高さ。
    float m_hoverHeight = 10.0f;

    /// 浮遊中の高さの振れ幅。
    float m_bobAmplitude = 2.0f;

    /// 同種のアイテム間で共有する読込済みモデル。
    inline static std::unique_ptr<TestModel> m_sharedModel;
    /// 共有資源を使用しているインスタンス数。最後の終了時に資源を解放する。
    inline static int m_instanceCount = 0;
    /// 同時に存在できる回復アイテムの上限数。
    static constexpr int MaxCount = 15;
    /// プレイヤーがアイテムを拾える判定半径。
    float m_pickupRadius = 14.0f;
    /// 現在の動作または演出を開始してからの経過秒数。
    float m_elapsed = 0;
    /// このインスタンスを共有モデルの使用数へ加算済みか。
    bool m_counted = false;
};

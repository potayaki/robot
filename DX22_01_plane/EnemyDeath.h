/// @file EnemyDeath.h
/// @brief 撃破済みの敵の見た目だけを短時間再生する。

#pragma once
#include "Object.h"

class EnemyDeath : public Object {
    /// 最後の姿勢を消すまでの秒数。
    float m_duration = 0;

protected:
    /// 撃破された瞬間からの経過秒数。
    float m_elapsed = 0;

    void StartTimer(float duration) {
        m_elapsed = 0;
        m_duration = duration;
    }

public:
    void Init() override {}

    void Update() override {
        // 生きていた敵とは別のオブジェクトなので、ここでは演出の経過時間だけを進める。
        m_elapsed += GameTime::DeltaSeconds();
        if (m_elapsed >= m_duration) {
            Destroy();
        }
    }

    void Uninit() override {}
};

/// @file EnemyDeathTests.cpp
/// @brief 撃破後の見た目の寿命が、描画FPSやレベルアップ中の待ち時間に依存しないことを確認する。

#include "../DX22_01_plane/EnemyDeath.h"
#include "../DX22_01_plane/EnemyTarget.h"
#include <cassert>
#include <type_traits>

namespace {
    class TestDeath final : public EnemyDeath {
    public:
        void Init() override {
            StartTimer(0.75f);
        }

        void Draw(Camera*) override {}
    };

    // ミサイルやミニマップは EnemyTarget から候補を集める。
    static_assert(!std::is_base_of_v<EnemyTarget, TestDeath>);

    void Frame(TestDeath& death, double seconds, bool paused) {
        GameTime::BeginFrame(seconds, 1, paused);
        while (GameTime::NextStep() && !death.IsDead()) {
            death.Update();
        }
    }
} // namespace

int main() {
    for (int fps : {30, 60, 144}) {
        TestDeath death;
        death.Init();
        assert(death.GetCollisionSphere().radius == 0);

        // 演出の寿命はゲーム内の時間で数える。停止中に実時間だけを進めても消えないことを試す。
        Frame(death, 5, true);
        assert(!death.IsDead());
        for (int i = 0; i < fps / 2; ++i) {
            Frame(death, 1.0 / fps, false);
        }
        assert(!death.IsDead());
        Frame(death, 9, true);
        assert(!death.IsDead());

        Frame(death, 0.26, false);
        assert(death.IsDead());
    }
}

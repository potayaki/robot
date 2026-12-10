/// @file FinalVictorySequenceTests.cpp
/// @brief ボスの死亡演出と勝利表示を順に再生し、表示が終わるまでクリア遷移しないことを検証する。
#include "../DX22_01_plane/EnemyDeath.h"
#include "../DX22_01_plane/FinalVictorySequence.h"
#include <cassert>

namespace {
    class TestDeath final : public EnemyDeath {
        void Draw(Camera*) override {}
    };
} // namespace

int main() {
    TestDeath death;
    for (int fps : {30, 60, 144}) {
        FinalVictorySequence sequence;
        assert(!sequence.IsActive());
        assert(!sequence.AdvanceBanner(1.0));
        sequence.WatchDeath(death);
        assert(sequence.IsActive() && sequence.Death() == &death);
        assert(!sequence.AdvanceBanner(2.5) && !sequence.ShowingBanner());
        assert(sequence.Announce() && sequence.Death() == nullptr);
        assert(sequence.ShowingBanner() && sequence.BannerElapsed() == 0.0f);

        // 勝利表示の時計をフレーム単位で進め、表示時間が終わるまでは画面遷移を許さない。
        int frames = 0;
        while (!sequence.AdvanceBanner(1.0 / fps)) {
            ++frames;
            assert(frames < fps * 3);
            // 二重通知でも時計を戻さず、勝利音を鳴らし直さない。
            assert(!sequence.Announce());
        }
        const double elapsed = static_cast<double>(frames + 1) / fps;
        assert(elapsed >= 2.49 && elapsed <= 2.5 + 1.01 / fps);
        assert(sequence.BannerElapsed() == FinalVictorySequence::BannerSeconds);
    }

    // 死亡演出の対象が得られない場合は直接勝利を表示し、その場合も表示時間を守る。
    FinalVictorySequence fallback;
    assert(fallback.Announce()); // モデルがない場合も同じ勝利表示を出せる。
    assert(!fallback.AdvanceBanner(-10.0) && fallback.BannerElapsed() == 0.0f);
    assert(!fallback.AdvanceBanner(8.0)); // 長い描画停止だけでは読み飛ばさない。
    fallback = {}; // シーン変更・再挑戦で持ち越さない。
    assert(!fallback.IsActive() && !fallback.ShowingBanner());
}

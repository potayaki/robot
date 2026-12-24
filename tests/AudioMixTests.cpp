/// @file AudioMixTests.cpp
/// @brief 場面に応じた音量と、16bit PCMのループ境界を出力デバイスなしで検証する。

#include "../DX22_01_plane/AudioMix.h"
#include <cassert>

int main() {
    using namespace AudioMix;
    const auto field = Target(Scene::Field, false, false, true);
    const auto boss = Target(Scene::Boss, false, false, true);
    assert(field.field > 0 && field.boss == 0 && field.forest > 0);
    assert(boss.boss > 0 && boss.field == 0 && boss.forest < field.forest);
    assert(Target(Scene::Title, false, false, true).forest == 0);
    assert(Target(Scene::Boss, false, false, false).field == field.field);
    assert(Target(Scene::Field, true, false, true).field < field.field);
    assert(Target(Scene::Boss, true, false, true).boss < boss.boss);
    assert(Target(Scene::Field, false, true, true).forest < field.forest);
    const auto result = Target(Scene::Result, false, false, true);
    assert(result.field == 0 && result.boss == 0 && result.forest == 0);
    assert(Pan(0, 0) == 0 && Pan(0, -50) == 0);
    assert(Pan(10, 50) > 0 && Pan(10, 50) == -Pan(-10, 50));
    assert(Pan(100, 0) < 1 && Pan(-100, 0) > -1);
    assert(ExplosionGain(0) == 1 && ExplosionGain(120) > ExplosionGain(400));
    assert(ExplosionGain(400) == ExplosionGain(2000) && ExplosionGain(400) > 0);

    for (int fps : {30, 60, 120}) {
        float volume = 0;
        for (int i = 0; i < fps; ++i) {
            volume = Fade(volume, boss.boss, 1.0f / fps);
            assert(volume >= 0 && volume <= boss.boss);
        }
        assert(volume == boss.boss);
        for (int i = 0; i < fps; ++i) {
            volume = Fade(volume, 0, 1.0f / fps);
        }
        assert(volume == 0);
    }

    // 左右に異なる値を入れ、無音の切り詰め後も左右が入れ替わらないことを確認。
    std::vector<int16_t> input(2 * 3000);
    for (int i = 100; i < 2100; ++i) {
        input[2 * i] = 2100 - i;
        input[2 * i + 1] = -input[2 * i];
    }
    std::vector<unsigned char> pcm(input.size() * sizeof(int16_t));
    std::memcpy(pcm.data(), input.data(), pcm.size());
    auto fieldLoop = pcm;
    auto bossLoop = pcm;
    PrepareWave(fieldLoop, 2, 60, WaveUse::FieldMusic);
    PrepareWave(bossLoop, 2, 60, WaveUse::BossMusic);
    assert(fieldLoop.size() == 1920 * 4);
    assert(bossLoop.size() == 1600 * 4);
    auto effect = pcm;
    PrepareWave(effect, 2, 1000, WaveUse::Effect);
    assert(effect.size() < pcm.size() && effect.size() % 4 == 0);
    PrepareWave(pcm, 2, 1000, WaveUse::Forest);
    assert(pcm.size() + 500 * 4 == effect.size());
    const size_t samples = pcm.size() / 2;
    std::memcpy(input.data(), pcm.data(), pcm.size());
    assert(input.front() > 0 && input[0] == -input[1]);
    assert(input[samples - 2] == -input[samples - 1]);
    assert(std::abs(input[samples - 2] - input[0]) < 6);
    std::vector<unsigned char> silence(8000);
    PrepareWave(silence, 2, 1000, WaveUse::BossMusic);
    assert(silence.empty());
    PrepareWave(effect, 2, 48000, WaveUse::FieldMusic);
    assert(effect.empty());
}

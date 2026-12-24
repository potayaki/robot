/// @file AudioMix.h
/// @brief 場面ごとの音量バランスと実時間でのフェード。

#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace AudioMix {
    enum class Scene {
        Title,
        Field,
        Boss,
        Result
    };

    struct Levels {
        /// タイトルと通常戦で共有する曲の音量。
        float field = 0;
        /// ボス戦の曲の音量。
        float boss = 0;
        /// 森の環境音の音量。
        float forest = 0;
    };

    inline Levels Target(Scene scene, bool paused, bool fortress, bool hasBossMusic) {
        if (scene == Scene::Result) {
            return {};
        }
        if (scene == Scene::Title) {
            return {0.20f, 0, 0};
        }
        const bool boss = scene == Scene::Boss;
        const bool switchTrack = boss && hasBossMusic;
        // 強化選択や装備確認中は曲の位置を保ったまま決定音を通す。
        const float music = paused ? 0.37f : 1.0f;
        const float wind = (fortress ? 0.07f : 0.24f) * (boss ? 0.4f : 1.0f);
        return {switchTrack ? 0.0f : 0.29f * music, switchTrack ? 0.19f * music : 0.0f, wind};
    }

    inline float Fade(float current, float target, float seconds) {
        // 実時間で約0.6秒かけて切り替える。ロード直後の長いフレームは除く。
        constexpr float Rate = 0.5f;
        const float step = Rate * std::clamp(seconds, 0.0f, 0.1f);
        return current + std::clamp(target - current, -step, step);
    }

    /// カメラから見た水平方向を左右の定位に反映し、画面端でも反対の耳に音を残す。
    inline float Pan(float viewX, float viewZ) {
        const float range = (std::max)(1.0f, std::hypot(viewX, viewZ));
        return std::clamp(1.3f * viewX / range, -0.8f, 0.8f);
    }

    inline float ExplosionGain(float distance) {
        // カメラ反動と同じ距離を目安にし、遠くの着弾も聞き取れる音量を残す。
        constexpr float Range = 370.0f;
        return std::lerp(1.0f, 0.32f, std::clamp(distance / Range, 0.0f, 1.0f));
    }

    enum class WaveUse {
        Effect,
        Forest,
        FieldMusic,
        BossMusic
    };

    /// 16bit PCMの無音を除き、ループでは末尾に冒頭を重ねて継ぎ目の段差をなくす。
    inline void PrepareWave(std::vector<unsigned char>& pcm, size_t channels, size_t rate, WaveUse use) {
        const size_t stride = channels * sizeof(int16_t);
        if (!stride || !rate || pcm.size() % stride != 0) {
            pcm.clear();
            return;
        }
        const auto sample = [&](size_t index) {
            int16_t value;
            std::memcpy(&value, pcm.data() + index * sizeof(value), sizeof(value));
            return static_cast<int>(value);
        };
        const size_t count = pcm.size() / sizeof(int16_t);
        int peak = 0;
        for (size_t i = 0; i < count; ++i) {
            peak = (std::max)(peak, std::abs(sample(i)));
        }
        if (peak < 32) {
            pcm.clear();
            return;
        }
        const int threshold = (std::max)(8, peak / 200);
        size_t first = 0;
        size_t end = count;
        while (first < end && std::abs(sample(first)) < threshold) {
            ++first;
        }
        while (end > first && std::abs(sample(end - 1)) < threshold) {
            --end;
        }
        // 発音の直前に2ms、余韻に最大30ms残す。全チャンネルを同一フレームで切る。
        size_t beginFrame = first / channels - (std::min)(first / channels, rate / 500);
        size_t endFrame = (std::min)(count / channels, (end + channels - 1) / channels + rate * 30 / 1000);
        if (use != WaveUse::Effect && endFrame - beginFrame < rate) {
            pcm.clear();
            return;
        }
        size_t overlap = 0;
        if (use == WaveUse::Forest) {
            overlap = rate / 2;
        } else if (use == WaveUse::FieldMusic || use == WaveUse::BossMusic) {
            // 両曲とも16小節（64拍）で先頭に戻す。冒頭20msの無音に末尾を重ねて拍間を保つ。
            const size_t bpm = use == WaveUse::FieldMusic ? 120 : 144;
            const size_t loopFrames = rate * 60 * 64 / bpm;
            overlap = rate / 50;
            if (loopFrames + overlap <= count / channels) {
                beginFrame = 0;
                endFrame = loopFrames + overlap;
            }
        }
        for (size_t frame = 0; frame < overlap; ++frame) {
            const float t = static_cast<float>(frame) / static_cast<float>(overlap);
            for (size_t ch = 0; ch < channels; ++ch) {
                const size_t tail = (endFrame - overlap + frame) * channels + ch;
                const size_t head = (beginFrame + frame) * channels + ch;
                const auto value =
                    static_cast<int16_t>(std::lerp(float(sample(tail)), float(sample(head)), t));
                std::memcpy(pcm.data() + tail * sizeof(value), &value, sizeof(value));
            }
        }
        pcm.resize(endFrame * stride);
        pcm.erase(pcm.begin(), pcm.begin() + (beginFrame + overlap) * stride);
    }
} // namespace AudioMix

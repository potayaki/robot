/// @file LowHealthGlitchStrength.h
/// @brief HPの割合から画面ノイズの強さを求める計算。

#pragma once

/// 撃破直前と撃破後の演出が共有する最大ノイズ強度。
inline constexpr float PeakLowHealthGlitchStrength = 2.0f;

inline float LowHealthGlitchStrength(int hp, int maxHp) {
    // 最大HPの半分で0%、残り1HPで200%になるよう、間を直線で補間する。
    const double startHp = maxHp * 0.5;
    if (maxHp <= 0 || hp >= startHp) {
        return 0;
    }
    if (hp <= 1) {
        return PeakLowHealthGlitchStrength;
    }
    return static_cast<float>(PeakLowHealthGlitchStrength * (startHp - hp) / (startHp - 1.0));
}

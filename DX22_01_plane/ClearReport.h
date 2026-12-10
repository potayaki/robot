/// @file ClearReport.h
/// @brief 戦闘終了時に確定し、勝利画面へ渡す機体の記録。
#pragma once

#include "RunWeaponStats.h"
#include "SurvivorProgression.h"

inline const char8_t* RunWeaponName(RunWeapon weapon) {
    switch (weapon) {
        case RunWeapon::Bullet:
            return u8"通常弾";
        case RunWeapon::Missile:
            return u8"ミサイル";
        case RunWeapon::Turret:
            return GetUpgradeDefinition(UpgradeId::Turret).name;
        case RunWeapon::Orbit:
            return GetUpgradeDefinition(UpgradeId::Orbit).name;
        case RunWeapon::Shockwave:
            return GetUpgradeDefinition(UpgradeId::Shockwave).name;
        case RunWeapon::Lightning:
            return GetUpgradeDefinition(UpgradeId::Lightning).name;
        case RunWeapon::Landing:
            return u8"着地衝撃";
        default:
            return u8"";
    }
}

struct ClearReport {
    /// 敵HPを最も多く削った武器とその累計ダメージ。
    std::optional<RunWeapon> mainWeapon;
    int damage = 0;
    /// レベルアップで最も多く選んだスキル、その選択回数、クリア時のレベル。
    std::optional<UpgradeId> topSkill;
    int choices = 0;
    int skillRank = 0;

    static ClearReport Capture(const RunWeaponStats& weapons, const SurvivorProgression& skills) {
        ClearReport report;

        // まず与えたダメージで武器を選ぶ。与えたダメージがなければ武器は未選択のままにする。
        report.mainWeapon = weapons.MainWeapon();
        if (report.mainWeapon) {
            report.damage = weapons.Damage(*report.mainWeapon);
        }

        // スキルは選択回数で選ぶ。画面に表示する回数と最終ランクをここで一緒に控える。
        report.topSkill = skills.MostSelectedSkill();
        if (report.topSkill) {
            report.choices = skills.SelectionCount(*report.topSkill);
            report.skillRank = skills.Rank(*report.topSkill);
        }
        return report;
    }
};

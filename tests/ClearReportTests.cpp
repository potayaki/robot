/// @file ClearReportTests.cpp
/// @brief 武器別の実績とスキル選択がクリア時点の値に確定することを検証する。
#include "../DX22_01_plane/ClearReport.h"
#include <cassert>

int main() {
    SurvivorProgression skills(17);
    RunWeaponStats weapons;
    const auto empty = ClearReport::Capture(weapons, skills);
    assert(!empty.mainWeapon && !empty.topSkill);

    // 通常弾とミサイルを同点にした後、ミサイルを一点上にして最多ダメージの武器が変わるかを見る。
    weapons.Record(RunWeapon::Bullet, 4);
    weapons.Record(RunWeapon::Missile, 7);
    weapons.Record(RunWeapon::Bullet, 3);
    weapons.Record(RunWeapon::Turret, 0);
    assert(weapons.MainWeapon() == RunWeapon::Bullet);
    weapons.Record(RunWeapon::Missile, 1);
    skills.AddExperience(UpgradeBalance::InitialRequiredExperience);
    UpgradeId pick;
    assert(skills.Select(0, pick));
    const auto victory = ClearReport::Capture(weapons, skills);
    assert(victory.mainWeapon == RunWeapon::Missile && victory.damage == 8);
    assert(victory.topSkill == pick && victory.choices == 1 && victory.skillRank == 1);

    // 確定後に別の武器で記録を更新しても、すでに表示したクリア成績は確定時点のままになる。
    weapons.Record(RunWeapon::Landing, 12);
    assert(weapons.MainWeapon() == RunWeapon::Landing && victory.mainWeapon == RunWeapon::Missile);
    for (int i = 0; i < static_cast<int>(RunWeapon::Count); ++i) {
        assert(*RunWeaponName(static_cast<RunWeapon>(i)) != u8'\0');
    }
    return 0;
}

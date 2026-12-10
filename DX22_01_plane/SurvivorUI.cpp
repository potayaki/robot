/// @file SurvivorUI.cpp
/// @brief CPlayerの成長表示、報酬選択、装備詳細、デバッグ操作。

#include "CPlayer.h"
#include "CBossBattle.h"
#include "Game.h"
#include "GameMenuButton.h"
#include "GameUIFont.h"
#include "imgui.h"
#include <algorithm>
#ifdef _DEBUG
#include "CEnemySpawn.h"
#include "CAutoturret.h"
#include "CBoarEnemy.h"
#include "CGhostEnemy.h"
#include "EnemyRarity.h"
#include "CExperienceOrbManager.h"
#include "CMissile.h"
#include "ExplosionManager.h"
#include <cmath>
#include <cstdio>
#endif

namespace {
    // C++20のu8文字列を、ImGuiが使うUTF-8のchar文字列へ渡すための補助関数。
    const char* Text(const char8_t* value) {
        return reinterpret_cast<const char*>(value);
    }

    // HUDは表示専用。移動・サイズ保存・入力を無効にし、毎フレーム指定位置へ描画する。
    // 装備一覧だけはNoInputsを外して、詳細を開くボタンを操作できるようにしている。
    constexpr ImGuiWindowFlags HudFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                                          ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                                          ImGuiWindowFlags_AlwaysAutoResize;
} // namespace

#ifdef _DEBUG
namespace {
    constexpr ImVec4 FullBlastColor(1.0f, 0.45f, 0.12f, 1.0f);
    constexpr ImVec4 OuterBlastColor(0.2f, 0.8f, 1.0f, 1.0f);

    void SelectDebugBlast(ExplosionManager& manager) {
        const auto& history = manager.GetDebugMissileBlasts();
        if (history.empty()) {
            return;
        }
        char preview[64];
        if (manager.m_debugSelectedBlastId == 0) {
            std::snprintf(preview, sizeof(preview), Text(u8"最新を追う（#%u）"), history.back().id);
        } else {
            std::snprintf(preview, sizeof(preview), Text(u8"着弾 #%u"), manager.m_debugSelectedBlastId);
        }
        if (ImGui::BeginCombo(Text(u8"着弾履歴"), preview)) {
            if (ImGui::Selectable(Text(u8"最新を追う"), manager.m_debugSelectedBlastId == 0)) {
                manager.m_debugSelectedBlastId = 0;
            }
            for (auto it = history.rbegin(); it != history.rend(); ++it) {
                char label[96];
                std::snprintf(label, sizeof(label), Text(u8"#%u　%.2f秒　命中 %zu 体"), it->id, it->gameTime,
                              it->hits.size());
                if (ImGui::Selectable(label, manager.m_debugSelectedBlastId == it->id)) {
                    manager.m_debugSelectedBlastId = it->id;
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::SmallButton(Text(u8"着弾履歴をクリア"))) {
            manager.ClearDebugMissileBlasts();
        }
    }

    // ワールド上の二つの球を真上から表示する。敵の中心が球の外でも、体が重なると命中する。
    void DrawBlastDiagram(float inner, float outer, const MissileBlastDebugSample* sample) {
        constexpr float side = 104.0f;
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const ImVec2 center(pos.x + side * 0.5f, pos.y + side * 0.5f);
        float extent = UpgradeBalance::BaseMissileBlastRadius *
                       UpgradeBalance::MissileBlastScale(UpgradeBalance::BlastExpansionMaxRank);
        if (sample) {
            for (const auto& hit : sample->hits) {
                extent = (std::max)({extent, std::abs(hit.center.x - sample->center.x),
                                     std::abs(hit.center.z - sample->center.z)});
            }
        }
        const float scale = (side * 0.5f - 4.0f) / extent;
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddCircleFilled(center, outer * scale, IM_COL32(30, 90, 115, 110));
        draw->AddCircleFilled(center, inner * scale, IM_COL32(140, 65, 24, 150));
        draw->AddCircle(center, outer * scale, ImGui::GetColorU32(OuterBlastColor));
        draw->AddCircle(center, inner * scale, ImGui::GetColorU32(FullBlastColor));
        if (sample) {
            for (const auto& hit : sample->hits) {
                const ImVec2 dot(center.x + (hit.center.x - sample->center.x) * scale,
                                 center.y - (hit.center.z - sample->center.z) * scale);
                draw->AddCircleFilled(dot, 3.0f,
                                      ImGui::GetColorU32(hit.full ? FullBlastColor : OuterBlastColor));
                if (ImGui::IsWindowHovered() &&
                    ImGui::IsMouseHoveringRect(ImVec2(dot.x - 4, dot.y - 4), ImVec2(dot.x + 4, dot.y + 4))) {
                    ImGui::SetTooltip(Text(u8"命中時の敵の中心（X, Y, Z）：%.1f, %.1f, %.1f\n%d ダメージ"),
                                      hit.center.x, hit.center.y, hit.center.z, hit.damage);
                }
            }
        }
        draw->AddCircleFilled(center, 1.5f, IM_COL32_WHITE);
        ImGui::Dummy(ImVec2(side, side));
    }

    void DrawMissileBlastDebugUI(ExplosionManager& manager, int rank, int damage) {
        ImGui::Checkbox(Text(u8"着弾位置に爆風と命中した敵を表示"), &manager.m_debugShowMissileBlast);
        SelectDebugBlast(manager);
        const auto* sample = manager.GetDisplayedDebugMissileBlast();
        const float scale = UpgradeBalance::MissileBlastScale(rank);
        const float inner = sample ? sample->fullRadius : UpgradeBalance::BaseMissileFullDamageRadius * scale;
        const float outer = sample ? sample->outerRadius : UpgradeBalance::BaseMissileBlastRadius * scale;
        if (sample) {
            ImGui::Text(Text(u8"着弾 #%u（%.2f秒）　命中 %zu 体"), sample->id, sample->gameTime,
                        sample->hits.size());
        } else {
            ImGui::Text(Text(u8"次の発射　爆風拡張 Lv.%d"), rank);
        }
        const bool sideBySide = ImGui::GetContentRegionAvail().x >= 330.0f;
        DrawBlastDiagram(inner, outer, sample);
        if (sideBySide) {
            ImGui::SameLine();
        }
        ImGui::BeginGroup();
        ImGui::TextColored(FullBlastColor, Text(u8"内側　半径 %.1f / %d ダメージ"), inner,
                           sample ? sample->fullDamage : damage);
        ImGui::TextColored(OuterBlastColor, Text(u8"外周　半径 %.1f / %d ダメージ"), outer,
                           sample ? sample->outerDamage : CMissile::OuterBlastDamage(damage));
        if (sample) {
            ImGui::Text(Text(u8"内側 %d 体 / 外周 %d 体"), sample->fullHits, sample->outerHits);
        }
        ImGui::EndGroup();
        if (sample) {
            ImGui::TextWrapped(Text(u8"次の発射（爆風拡張 Lv.%d）：内側 %.1f / 外周 %.1f"), rank,
                               UpgradeBalance::BaseMissileFullDamageRadius * scale,
                               UpgradeBalance::BaseMissileBlastRadius * scale);
        }
        ImGui::TextWrapped("%s", Text(u8"図は真上から見た爆風です。白い点は爆心、色付きの点は命中時の敵の中心"
                                      u8"です。ダメージは敵の防御補正前の値です。"));
    }
} // namespace

void CPlayer::DrawSurvivorDebugUI() {
    const auto display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(12, 245), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(480, (std::max)(240.0f, display.y - 265)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Skill Debug")) {
        ImGui::End();
        return;
    }

    // ウィンドウ全体をスクロールできるため、画面の高さが小さくても全スキルを選べる。
    ImGui::TextWrapped("%s", Text(u8"スキル名で1段階強化 / -1で1段階下げる（Lv.0で解除）"));
    if (ImGui::Checkbox(Text(u8"ゲーム一時停止"), &m_debugPaused)) {
        // チェックを切り替えたフレームから自由視点を使い、解除時には保存した視点へ戻す。
        Game::GetInstance()->GetCamera()->SetDebugFreeCamera(m_debugPaused);
    }
    ImGui::SameLine();
    ImGui::Checkbox(Text(u8"無敵"), &m_debugInvincible);
    if (ImGui::SliderInt("HP", &m_hp, 0, GetMaxHp())) {
        m_hp = std::clamp(m_hp, 0, GetMaxHp());
    }

    if (m_debugPaused) {
        Game::GetInstance()->GetCamera()->DrawDebugFreeCameraUI();
    }

    if (ImGui::CollapsingHeader(Text(u8"ミサイルの爆風"))) {
        for (auto* manager : Game::GetInstance()->GetObjects<ExplosionManager>()) {
            const int damage = UpgradeBalance::MissileDamage(m_progression.Rank(UpgradeId::MissilePower));
            DrawMissileBlastDebugUI(*manager, m_progression.Rank(UpgradeId::BlastExpansion), damage);
        }
    }
    if (ImGui::CollapsingHeader(Text(u8"経験値オーブの回収"))) {
        for (auto* manager : Game::GetInstance()->GetObjects<CExperienceOrbManager>()) {
            manager->DrawDebugUI(*this);
        }
    }

    for (auto battle : Game::GetInstance()->GetObjects<CBossBattle>()) {
        battle->DrawDebugUI();
    }

    CBoarEnemy::DrawDebugUI();
    CGhostEnemy::DrawDebugUI();

    if (ImGui::CollapsingHeader(Text(u8"ロボットのアニメーション"))) {
        // 見た目だけの確認。移動位置や攻撃判定は変えず、実測した秒数で再生する。
        ImGui::Combo("Animation preview", &m_debugRobotMotion,
                     "Automatic\0Idle\0Forward\0Backward\0Left\0Right\0");
        ImGui::TextWrapped("%s", Text(u8"Automaticで通常操作に戻ります。一時停止中は再生も止まります。"));
        // クリップのプレビュー中はIKを使わないため、Automaticに戻してから調整する。
        ImGui::BeginDisabled(m_debugRobotMotion != 0 || m_hp <= 0);
        if (m_body) {
            m_body->DrawIKDebugUI();
        }
        ImGui::EndDisabled();
        if (m_debugRobotMotion != 0) {
            ImGui::TextWrapped("%s", Text(u8"IKを調整するにはAnimation previewをAutomaticにしてください。"));
        }
        ImGui::Separator();
        // HPを通常の死亡判定へ渡すため、無敵中でも演出だけを簡単に確認できる。
        if (ImGui::Button(Text(u8"死亡演出を確認（HP 0）"))) {
            SetHP(0);
        }
        ImGui::SameLine();
        if (ImGui::Button(Text(u8"全回復して復帰"))) {
            SetHP(GetMaxHp());
        }
    }

    if (ImGui::CollapsingHeader(Text(u8"経験値・攻撃・敵の確認"))) {
        ImGui::Text("Lv.%d / EXP %.1f / %.0f / KILLS %d", m_progression.Level(),
                    m_progression.Experience() / static_cast<float>(UpgradeBalance::ExperienceUnit),
                    m_progression.RequiredExperience() / static_cast<float>(UpgradeBalance::ExperienceUnit),
                    m_kills);
        ImGui::SliderInt(Text(u8"追加経験値"), &m_debugExperience, 1, 100, "%d",
                         ImGuiSliderFlags_AlwaysClamp);
        ImGui::BeginDisabled(m_hp <= 0 || IsChoosingUpgrade());
        if (ImGui::Button(Text(u8"経験値を追加"))) {
            // 撃破数を増やさず、経験値だけ追加する。
            GainExperience(m_debugExperience);
        }
        ImGui::EndDisabled();

        ImGui::Text(Text(u8"通常弾：残り %.2f 秒 / 間隔 %.3f 秒"), (std::max)(0.0f, m_currentBulletTime),
                    m_bulletTime);
        ImGui::Text(Text(u8"ミサイル：残り %.2f 秒 / 間隔 %.2f 秒"), (std::max)(0.0f, m_currentMissileTime),
                    m_missileTime);
        ImGui::Text(Text(u8"衝撃波 %.2f 秒 / 電撃 %.2f 秒"), (std::max)(0.0f, m_shockwaveTimer),
                    (std::max)(0.0f, m_lightningTimer));
        for (auto manager : Game::GetInstance()->GetObjects<AutoTurretManager>()) {
            ImGui::Text(Text(u8"相棒 %d / 1体 / 攻撃待ち %.2f 秒"), manager->GetActiveCount(),
                        manager->GetPool().front()->GetAttackCooldown());
        }
        if (ImGui::Button(Text(u8"攻撃待ち時間をリセット"))) {
            // 未取得の自動武器は発動しない。取得済みの武器を次の更新で確認できる。
            m_currentBulletTime = 0;
            m_currentMissileTime = 0;
            for (auto manager : Game::GetInstance()->GetObjects<AutoTurretManager>()) {
                manager->GetPool().front()->SetAttackCooldown(0.0f);
            }
            m_shockwaveTimer = 0;
            m_lightningTimer = 0;
        }

        for (auto spawner : Game::GetInstance()->GetObjects<CEnemySpawn>()) {
            ImGui::PushID(spawner);
            ImGui::Checkbox(Text(u8"敵の自動出現"), &spawner->m_debugSpawnEnabled);
            // 上限を下げても現在の敵は削除せず、次回以降の自動出現を制限する。
            ImGui::SliderInt(Text(u8"開始時の出現上限"), &spawner->m_maxEnemyCount, 0,
                             EnemySpawning::AliveLimit, "%d", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderInt(Text(u8"開始時の1回の出現数"), &spawner->m_enemyCount, 0,
                             EnemySpawning::PackLimit, "%d", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat(Text(u8"開始時の出現間隔（秒）"), &spawner->m_spawnInterval,
                               EnemySpawning::MinimumInterval, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            const auto pressure = spawner->GetPressure(Game::GetInstance()->m_gameTime);
            ImGui::Text(Text(u8"現在：%d体ずつ / %.2f秒間隔 / 上限%d体"), pressure.packSize,
                        pressure.interval, pressure.maxAlive);
            ImGui::Text(Text(u8"増加段階：%d / %d（生存60秒ごと）"), pressure.stage,
                        EnemySpawning::RampMaxStage);
            int counts[3]{};
            for (auto enemy : Game::GetInstance()->GetObjects<EnemyTarget>()) {
                if (!enemy->IsDead() && enemy->GetActive()) {
                    ++counts[static_cast<int>(enemy->GetRarity())];
                }
            }
            ImGui::Text(Text(u8"出現中 %d / %d体（通常 %d / 亜種 %d / 希少 %d）"),
                        counts[0] + counts[1] + counts[2], pressure.maxAlive, counts[0], counts[1],
                        counts[2]);
            ImGui::SliderInt(Text(u8"亜種の基本確率（%%）"), &spawner->m_variantPercent, 0, 60, "%d",
                             ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderInt(Text(u8"希少種の基本確率（%%）"), &spawner->m_rarePercent, 0, 20, "%d",
                             ImGuiSliderFlags_AlwaysClamp);
            int rarityChoice = spawner->m_debugRarity + 1;
            if (ImGui::Combo(Text(u8"出現する種別"), &rarityChoice,
                             Text(u8"自動抽選\0通常種のみ\0亜種のみ\0希少種のみ\0"))) {
                spawner->m_debugRarity = rarityChoice - 1;
            }
            ImGui::TextWrapped(
                "%s", Text(u8"奥のエリアほど亜種・希少種が増えます。種別の変更は次の出現から反映。"));
            ImGui::TextWrapped(
                "%s", Text(u8"時間とともに出現数・上限が増えます。一時停止・スキル選択中は進みません。"));
            ImGui::PopID();
        }
    }

    if (ImGui::CollapsingHeader(Text(u8"亜種・希少種の強さ"))) {
        for (const auto rarity : {EnemyRarity::Normal, EnemyRarity::Variant, EnemyRarity::Rare}) {
            const auto stats = EnemyVariants::Get(rarity);
            ImGui::Text(Text(u8"%s：HP %.0f倍 / 攻撃 %.1f倍 / 速度 %.2f倍 / 10粒の抽選重み %d倍"),
                        Text(EnemyVariants::Name(rarity)), stats.healthMultiplier, stats.damageMultiplier,
                        stats.speedMultiplier, stats.orbDropWeightMultiplier);
        }
        ImGui::TextWrapped("%s", Text(u8"攻撃力の端数は切り上げ。予告時間は通常種と共通です。"));
        ImGui::Text(Text(u8"プレゼント抽選：亜種 %d%% / 希少種 %d%%"),
                    EnemyVariants::PresentChance(0, EnemyRarity::Variant),
                    EnemyVariants::PresentChance(0, EnemyRarity::Rare));
        ImGui::TextUnformatted(Text(u8"スライム：青い亜種 / 金の希少種"));
        ImGui::TextUnformatted(Text(u8"フライ：紫の亜種 / 白銀の希少種"));
        ImGui::TextUnformatted(Text(u8"イノシシ：青鋼の亜種 / 橙の希少種"));
        ImGui::TextUnformatted(Text(u8"キノコ：紫の亜種 / 翡翠の希少種"));
        ImGui::TextUnformatted(Text(u8"ゴースト：紅の亜種 / 金の希少種"));
    }

    ImGui::Separator();
    ImGui::TextDisabled("%s", Text(u8"マウスを重ねると説明と現在の効果を表示"));
    if (m_hp <= 0) {
        ImGui::TextUnformatted(Text(u8"HPを上げるとスキルを変更できます。"));
    }
    for (int i = 0; i < static_cast<int>(UpgradeId::Count); ++i) {
        const auto id = static_cast<UpgradeId>(i);
        const auto& definition = GetUpgradeDefinition(id);
        const int rank = m_progression.Rank(id);
        const bool maxed = rank >= definition.maxRank;
        ImGui::PushID(i);
        // 保存済みの細いウィンドウでも、減少ボタンと現在レベルを同じ行に収める。
        const float decreaseWidth = ImGui::CalcTextSize("-1").x + ImGui::GetStyle().FramePadding.x * 2;
        const float levelWidth = ImGui::CalcTextSize("Lv.5 / 5  MAX").x;
        const float nameWidth = (std::max)(100.0f, ImGui::GetContentRegionAvail().x - decreaseWidth -
                                                       levelWidth - ImGui::GetStyle().ItemSpacing.x * 2);
        ImGui::BeginDisabled(maxed || m_hp <= 0 || IsChoosingUpgrade());
        if (ImGui::Button(Text(definition.name), ImVec2(nameWidth, 30))) {
            DebugGiveUpgrade(id);
        }
        ImGui::EndDisabled();
        // 最大レベルでボタンが無効でも、説明は読めるようにする。
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
            ImGui::TextWrapped("%s", Text(definition.description));
            if (rank > 0) {
                ImGui::TextWrapped(Text(u8"現在：%s"), GetUpgradeEffectText(id, rank).c_str());
            }
            if (!maxed) {
                ImGui::TextWrapped(Text(u8"次のレベル：%s"), GetUpgradeEffectText(id, rank + 1).c_str());
            }
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(m_progression.Rank(id) == 0 || m_hp <= 0 || IsChoosingUpgrade());
        if (ImGui::Button("-1", ImVec2(decreaseWidth, 30))) {
            DebugRemoveUpgrade(id);
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", Text(u8"1段階下げる。Lv.0で未取得に戻ります。"));
        }
        ImGui::SameLine();
        ImGui::Text("Lv.%d / %d%s", m_progression.Rank(id), definition.maxRank,
                    m_progression.Rank(id) >= definition.maxRank ? "  MAX" : "");
        ImGui::PopID();
    }
    ImGui::End();
}
#endif

void CPlayer::DrawSurvivorUI() {
    // UIの位置とサイズは、現在のウィンドウのピクセル数を基準にする。
    const auto display = ImGui::GetIO().DisplaySize;

    // ----- 1. 詳細画面を開閉する入力 -----
    // Tabで安全に説明を読める。レベルアップ中は報酬選択を優先する。
    if (!IsChoosingUpgrade() && ImGui::IsKeyPressed(ImGuiKey_Tab, false)) {
        m_showLoadout = !m_showLoadout;
    }

    // ----- 2. 画面上部のレベル・HP・経験値ゲージ -----
    const float centerX = display.x * 0.5f;
    float width = (std::min)(560.0f, display.x * 0.48f);
    ImVec2 position(centerX - width * 0.5f, 110.0f);
    if (std::ranges::any_of(Game::GetInstance()->GetObjects<CBossBattle>(), &CBossBattle::IsBattleActive)) {
        // 中央のボスを見渡せるよう、ミニマップ右端と時計左端の間に収める。
        constexpr float margin = 16.0f;
        constexpr float mapRightOfCenter = -480.0f;
        constexpr float clockLeftOfCenter = -76.0f;
        const float left = (std::max)(margin, centerX + mapRightOfCenter + margin);
        const float room = centerX + clockLeftOfCenter - margin - left;
        if (room >= 180.0f) {
            width = (std::min)(320.0f, room);
            position = ImVec2(left, margin);
        } else {
            // 時計の左に短い一行も置けない場合は、その下の左端を使う。
            width = std::clamp(display.x - 2 * margin, 1.0f, 270.0f);
            const float clockBottom = display.y * 0.5f - 320.0f + 30.0f;
            position = ImVec2(margin, (std::max)(margin, clockBottom + margin));
        }
    }
    ImGui::SetNextWindowPos(position);
    ImGui::SetNextWindowSize(ImVec2(width, 0));
    ImGui::SetNextWindowBgAlpha(0.85f);
    ImGui::Begin("SurvivorStatus", nullptr, HudFlags);
    ImGui::TextWrapped("Lv.%d   HP %d / %d   KILLS %d", m_progression.Level(), m_hp, GetMaxHp(), m_kills);

    // 経験値は内部で100倍されているので、表示するときだけ元の単位へ戻す。
    char xp[80];
    snprintf(xp, sizeof(xp), "EXP %.1f / %.0f",
             m_progression.Experience() / static_cast<float>(UpgradeBalance::ExperienceUnit),
             m_progression.RequiredExperience() / static_cast<float>(UpgradeBalance::ExperienceUnit));
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.25f, 0.7f, 0.85f, 1));
    ImGui::ProgressBar(static_cast<float>(m_progression.Experience()) / m_progression.RequiredExperience(),
                       ImVec2(-1, 16), xp);
    ImGui::PopStyleColor();
    ImGui::End();

    // ----- 3. 戦闘中に表示する短い装備一覧 -----
    // 戦闘中は短い一覧、詳細は停止画面に分けて視界を塞がないようにする。
    ImGui::SetNextWindowPos(ImVec2(display.x - 16, 160), 0, ImVec2(1, 0));
    ImGui::SetNextWindowSize(ImVec2(310, 0));
    ImGui::SetNextWindowBgAlpha(0.8f);
    ImGui::Begin("SurvivorLoadout", nullptr, HudFlags & ~ImGuiWindowFlags_NoInputs);
    ImGui::TextUnformatted(Text(u8"装備 / スキル"));
    ImGui::Separator();
    ImGui::TextUnformatted(Text(u8"通常弾：左クリック"));
    ImGui::TextUnformatted(Text(u8"ミサイル：右クリックで敵か地面へ"));

    // 一覧は最大6種類まで。所持数は全部数え、残りの数と詳細画面の案内を出す。
    int ownedCount = 0;
    for (int i = 0; i < static_cast<int>(UpgradeId::Count); ++i) {
        const auto id = static_cast<UpgradeId>(i);
        const int rank = m_progression.Rank(id);
        if (rank > 0) {
            const auto& definition = GetUpgradeDefinition(id);
            if (ownedCount < 6) {
                ImGui::Text("%s  Lv.%d / %d", Text(definition.name), rank, definition.maxRank);
            }
            ++ownedCount;
        }
    }
    if (ownedCount == 0) {
        ImGui::TextDisabled("%s", Text(u8"強化はまだありません"));
    }
    if (ownedCount > 6) {
        ImGui::Text(Text(u8"ほか%d種類（詳細ですべて表示）"), ownedCount - 6);
    }

    // 報酬を選んでいる途中に別のモーダル画面を重ねないよう、一時的にボタンを無効にする。
    ImGui::BeginDisabled(IsChoosingUpgrade());
    if (GameMenuButton::Draw(Text(u8"Tab：効果の詳細を見る"), {-1, 30})) {
        m_showLoadout = true;
    }
    ImGui::EndDisabled();
    ImGui::End();

    // ----- 4. 装備・スキルの詳細画面 -----
    // m_showLoadoutはGame::Updateでも参照され、開いている間はゲーム進行を止める。
    // ImGuiのモーダル表示だけではゲーム内の敵・弾・タイマーは停止しない。
    // 装備一覧から開く詳細画面では、取得済みのランクに対応する性能を表示する。
    const char* detailsTitle = Text(u8"装備 / スキル詳細###SurvivorLoadoutDetails");
    if (m_showLoadout && !ImGui::IsPopupOpen(detailsTitle)) {
        ImGui::OpenPopup(detailsTitle);
    }
    ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, display.y * 0.5f), 0, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2((std::min)(760.0f, display.x - 32), (std::min)(720.0f, display.y - 40)));
    if (ImGui::BeginPopupModal(detailsTitle, nullptr,
                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoResize)) {
        // 閉じる場合もBegin/Endを通し、ImGui側のモーダル状態を確実に解除する。
        if (!m_showLoadout) {
            ImGui::CloseCurrentPopup();
        }
#ifdef _DEBUG
        Game::DrawDebugSceneMenu(true);
#endif
        ImGui::TextColored(ImVec4(0.5f, 0.85f, 1, 1), "%s",
                           Text(u8"ゲーム停止中 / Tab または下のボタンで戻る"));
        ImGui::TextUnformatted(
            Text(u8"スクロールで全スキルを確認できます。数値は現在の強化レベルの効果です。"));
        ImGui::Separator();

        // 下側に閉じるボタンの領域を残し、その上だけをスクロールできる領域にする。
        ImGui::BeginChild("LoadoutScroll", ImVec2(0, -45));
        ImGui::TextUnformatted(Text(u8"基本武器（最初から使用可能）"));
        ImGui::Text(Text(u8"通常弾：左クリック / ダメージ%d / %d発 / 平均発射間隔%.3f秒"),
                    1 + m_progression.Rank(UpgradeId::BulletPower),
                    1 + m_progression.Rank(UpgradeId::MultiShot), m_bulletTime);
        ImGui::Text(Text(u8"ミサイル：右クリック / ダメージ%d / %d発 / 平均発射間隔%.2f秒"),
                    UpgradeBalance::MissileDamage(m_progression.Rank(UpgradeId::MissilePower)),
                    m_currentRocketCount, m_missileTime);
        const auto blastEffect =
            GetUpgradeEffectText(UpgradeId::BlastExpansion, m_progression.Rank(UpgradeId::BlastExpansion));
        ImGui::TextWrapped("%s", blastEffect.c_str());
        if (ownedCount == 0) {
            ImGui::Spacing();
            ImGui::TextWrapped(
                "%s", Text(u8"敵を倒してレベルアップするか、プレゼントを拾うと武器・スキルを獲得できます。"));
        }

        // 所持している項目だけ、一般的な説明と現在の具体的な性能をセットで表示する。
        for (int i = 0; i < static_cast<int>(UpgradeId::Count); ++i) {
            const auto id = static_cast<UpgradeId>(i);
            const int rank = m_progression.Rank(id);
            if (rank <= 0) {
                continue;
            }
            const auto& definition = GetUpgradeDefinition(id);
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.5f, 0.85f, 1, 1), "%s  Lv.%d / %d", Text(definition.name), rank,
                               definition.maxRank);
            ImGui::TextWrapped("%s", Text(definition.description));
            const auto effect = GetUpgradeEffectText(id, rank);
            ImGui::TextWrapped(Text(u8"現在の効果：%s"), effect.c_str());
        }

        // BeginChild/EndChild、BeginPopupModal/EndPopupは必ず対応させる。
        ImGui::EndChild();
        if (GameMenuButton::Draw(Text(u8"閉じてゲームに戻る"), {-1, 32})) {
            m_showLoadout = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // ----- 5. 画面下部の「獲得した報酬」通知 -----
    // 説明を読んでいる間に通知が消えないよう、一時停止中は表示時間も減らさない。
    // プレゼントの結果は時間つきで知らせる。レベルアップの選択画面はこの後で扱う。
    if (m_rewardNoticeTime > 0) {
        if (!IsGameplayPaused()) {
            GameTime::CountDown(m_rewardNoticeTime, GameTime::UnscaledDeltaSeconds());
        }
        ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, display.y - 70), 0, ImVec2(0.5f, 1));
        ImGui::Begin("RewardNotice", nullptr, HudFlags);
        ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.35f, 1), "%s", m_rewardNotice.c_str());
        ImGui::End();
    }

    // ----- 6. レベルアップ時の最大3択 -----
    // ここから先は報酬の選択待ちがあるときだけ描画する。
    if (!IsChoosingUpgrade()) {
        return;
    }
    if (m_selectionDelay > 0) {
        // 選択待ちはゲーム停止中も実時間で減らし、0秒で入力を解禁する。
        GameTime::CountDown(m_selectionDelay, GameTime::UnscaledDeltaSeconds());
    }
    if (!ImGui::IsPopupOpen("SurvivorLevelUp")) {
        ImGui::OpenPopup("SurvivorLevelUp");
    }
    ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, display.y * 0.5f), 0, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2((std::min)(700.0f, display.x - 32), 0));
    ImGui::SetNextWindowBgAlpha(1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 12.0f));
    // モーダル表示に加えてGame側でも更新を止め、選択中は攻撃・移動・時間経過を防ぐ。
    if (ImGui::BeginPopupModal("SurvivorLevelUp", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar)) {
#ifdef _DEBUG
        Game::DrawDebugSceneMenu(true);
#endif
        // 説明は標準の18pxに保ち、候補を比較するための文字ほど大きく表示する。
        constexpr float headingScale = 32.0f / 18.0f;
        constexpr float choiceScale = 24.0f / 18.0f;
        constexpr float effectScale = 20.0f / 18.0f;
        constexpr float hintScale = 16.0f / 18.0f;
        constexpr ImVec4 detailColor(0.77f, 0.81f, 0.83f, 1.0f);
        ImGui::SetWindowFontScale(headingScale);
        ImGui::PushFont(GameUIFont::ForSize(ImGui::GetFontSize()));
        ImGui::TextColored(ImVec4(0.5f, 0.85f, 1, 1), "%s  Lv.%d", Text(u8"レベルアップ！"),
                           m_progression.Level());
        ImGui::PopFont();
        ImGui::SetWindowFontScale(hintScale);
        ImGui::PushStyleColor(ImGuiCol_Text, detailColor);
        ImGui::TextWrapped(Text(u8"クリックまたは候補の数字キーで選択　選択待ち：%d 回（ゲーム停止中）"),
                           m_progression.PendingChoices());
        ImGui::PopStyleColor();
        ImGui::Separator();

        // -1は未選択。クリックと数字キーの結果を、最後の確定処理へまとめて渡す。
        int selected = -1;
        const auto& choices = m_progression.Choices();
        ImGui::BeginDisabled(m_selectionDelay > 0);
        for (size_t i = 0; i < choices.size(); ++i) {
            const auto& definition = GetUpgradeDefinition(choices[i]);
            // 各候補を独立したボタンとして識別できるよう、ImGui用のIDを付ける。
            ImGui::PushID(static_cast<int>(i));
            char label[160];
            if (choices[i] == UpgradeId::Heal) {
                snprintf(label, sizeof(label), "%d. %s", static_cast<int>(i) + 1, Text(definition.name));
            } else {
                snprintf(label, sizeof(label), "%d. %s  Lv.%d", static_cast<int>(i) + 1,
                         Text(definition.name), m_progression.Rank(choices[i]) + 1);
            }
            ImGui::SetWindowFontScale(choiceScale);
            ImGui::PushFont(GameUIFont::ForSize(ImGui::GetFontSize()));
            if (GameMenuButton::Draw(label, {-1, 42})) {
                selected = static_cast<int>(i);
            }
            ImGui::PopFont();

            // 候補名のすぐ下に取得後の性能を並べ、操作や挙動の補足はその次に読む。
            ImGui::SetWindowFontScale(effectScale);
            ImGui::PushFont(GameUIFont::ForSize(ImGui::GetFontSize()));
            const auto nextEffect = GetUpgradeEffectText(choices[i], m_progression.Rank(choices[i]) + 1);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.99f, 0.86f, 0.63f, 1.0f));
            ImGui::TextWrapped(Text(u8"取得後：%s"), nextEffect.c_str());
            ImGui::PopStyleColor();
            ImGui::PopFont();
            ImGui::SetWindowFontScale(1.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, detailColor);
            ImGui::TextWrapped("%s", Text(definition.description));
            ImGui::PopStyleColor();
            ImGui::Spacing();

            // UIの入力イベントを使い、フレーム間の短い押下も取りこぼさない。
            // キーリピートは無効にして、長押しで次の報酬まで選ばれることを防ぐ。
            const auto numberKey = static_cast<ImGuiKey>(ImGuiKey_1 + static_cast<int>(i));
            const auto keypadKey = static_cast<ImGuiKey>(ImGuiKey_Keypad1 + static_cast<int>(i));
            if (m_selectionDelay == 0 &&
                (ImGui::IsKeyPressed(numberKey, false) || ImGui::IsKeyPressed(keypadKey, false))) {
                selected = static_cast<int>(i);
            }
            ImGui::PopID();
        }
        ImGui::EndDisabled();
        ImGui::SetWindowFontScale(1.0f);

        // 描画ループを抜けてから報酬を確定する。
        // Selectで候補配列が更新されるため、走査の途中では呼び出さない。
        if (selected >= 0) {
            UpgradeId granted;
            if (m_progression.Select(selected, granted)) {
                ApplyUpgradeEffects(granted, false);
                m_selectionDelay = 0.2f;

                // まとめて複数レベル上がった場合は閉じず、次の候補を同じ画面で表示する。
                if (!IsChoosingUpgrade()) {
                    ImGui::CloseCurrentPopup();
                }
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

/// @file GameClearScene.cpp
/// @brief 6本脚で左右に弾む勝利の動きと、今回の機体レポート。

#include "GameClearScene.h"
#include "DisplayPlinthMesh.h"
#include "Game.h"
#include "GameMenuButton.h"
#include "GameSettings.h"
#include "GameUIFont.h"
#include "SurvivorProgression.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace DirectX::SimpleMath;

namespace {
    constexpr float PlinthScale = 2.75f;
    constexpr float GroundY = 0.0f;

    // PlayerRobotModel の座標は判定球の中心。静止時は足元の10単位上に置く。
    constexpr float StandingY = GroundY + 10.0f;
    constexpr float StepWidth = 3.6f;
    constexpr float BeatSeconds = 0.88f;
    constexpr float FacingCameraYaw = DirectX::XM_PI + 0.25f;

    constexpr auto VictoryTitle = u8"ゲームクリア";
    constexpr auto ReportTitle = u8"今回の機体レポート";
    constexpr auto WeaponTitle = u8"主力武器";
    constexpr auto SkillTitle = u8"一番育てたスキル";
    constexpr auto DamageFormat = u8"与えたダメージ %d";
    constexpr auto ChoicesFormat = u8"%d 回選択   /   Lv.%d";
    constexpr auto NoRecord = u8"記録なし";
    constexpr auto ReturnTitle = u8"タイトルに戻る";

    const char* Text(const char8_t* value) {
        return reinterpret_cast<const char*>(value);
    }

    // 以下の高さと余白は基準解像度でのピクセル数。戦績と映像で同じ倍率を使う。
    constexpr float ReportHeadingHeight = 38.0f;
    constexpr float CardHeight = 100.0f;
    constexpr float CardGap = 12.0f;
    constexpr float ButtonGap = 20.0f;
    constexpr float ButtonHeight = 44.0f;
    constexpr float ReportHeight = ReportHeadingHeight + 2 * CardHeight + CardGap + ButtonGap + ButtonHeight;

    struct Layout {
        D3D11_VIEWPORT stage;
        ImVec2 report;
        float reportWidth;
        float scale;
    };

    Layout GetLayout(ImVec2 screen) {
        const bool stacked = screen.x < screen.y * 1.18f;
        const float scale = (std::min)(
            {1.55f, screen.x / (stacked ? 400.0f : 940.0f), screen.y / (stacked ? 700.0f : 570.0f)});
        const float margin = 24.0f * scale;
        const float top = 80.0f * scale;
        const float reportWidth = (std::min)(screen.x - 2 * margin, 362.0f * scale);
        const float reportHeight = ReportHeight * scale;
        const float right = screen.x - margin - reportWidth;
        const float reportY = stacked ? screen.y - margin - reportHeight
                                      : top + (screen.y - top - margin - reportHeight) * 0.5f;
        const float stageWidth = stacked ? screen.x - 2 * margin : right - 2 * margin;
        const float stageBottom = stacked ? reportY - CardGap * scale : screen.y - margin;
        return {{margin, top, (std::max)(1.0f, stageWidth), (std::max)(1.0f, stageBottom - top), 0, 1},
                {stacked ? (screen.x - reportWidth) * 0.5f : right, reportY},
                reportWidth,
                scale};
    }

    void DrawCard(ImVec2 pos, const Layout& layout, ImU32 accent, const char8_t* title, const char8_t* name,
                  const char* detail) {
        auto* draw = ImGui::GetBackgroundDrawList();
        const float scale = layout.scale;
        const ImVec2 end(pos.x + layout.reportWidth, pos.y + CardHeight * scale);
        draw->AddRectFilled(pos, end, IM_COL32(24, 43, 47, 255), 5 * scale);
        draw->AddRect(pos, end, IM_COL32(68, 91, 92, 255), 5 * scale);
        draw->AddLine({pos.x, pos.y + 10 * scale}, {pos.x, end.y - 10 * scale}, accent, 3 * scale);
        const float x = pos.x + 18 * scale;
        const float labelSize = 16 * scale;
        const float nameSize = 27 * scale;
        auto* labelFont = GameUIFont::ForSize(labelSize);
        draw->AddText(labelFont, labelSize, {x, pos.y + 10 * scale}, accent, Text(title));
        draw->AddText(GameUIFont::ForSize(nameSize), nameSize, {x, pos.y + (name ? 33 : 42) * scale},
                      name ? IM_COL32(247, 247, 236, 255) : IM_COL32(174, 191, 189, 255),
                      Text(name ? name : NoRecord));
        if (name) {
            draw->AddText(labelFont, labelSize, {x, pos.y + 71 * scale}, IM_COL32(192, 208, 207, 255),
                          detail);
        }
    }
} // namespace

void GameClearScene::AddGlyphs(ImFontGlyphRangesBuilder& glyphs) {
    for (const auto* label : {VictoryTitle, ReportTitle, WeaponTitle, SkillTitle, DamageFormat, ChoicesFormat,
                              NoRecord, ReturnTitle}) {
        glyphs.AddText(Text(label));
    }
}

GameClearScene::GameClearScene(const ClearReport& report) : m_report(report) {
    DisplayPlinthMesh mesh;
    m_plinth.Init(mesh);
    m_plinthFinish.Create("shader/titleDioramaVS.hlsl", "shader/resultPlinthPS.hlsl");
    m_shadows.Init(PlinthScale);
    m_robot.Init();
    m_robot.SetPosition(-StepWidth, StandingY, 0.0f);
    m_robot.SetRotation({0.0f, FacingCameraYaw, 0.0f});
}

void GameClearScene::Update() {
    const float delta = GameTime::DeltaSeconds();

    // 左右のジャンプを合わせて2拍とし、周期の前半と後半で進む方向を切り替える。
    m_danceSeconds = std::fmod(m_danceSeconds + delta, BeatSeconds * 2.0f);
    const float beat = m_danceSeconds / BeatSeconds;
    const bool movingRight = beat < 1.0f;

    // 各拍の中央で跳び、着地していったん踏ん張ってから反対側へ跳び返す。
    const float localBeat = beat - std::floor(beat);
    const float flight = std::clamp((localBeat - 0.16f) / 0.66f, 0.0f, 1.0f);
    const float hop = 4.0f * flight * (1.0f - flight);
    const float smooth = flight * flight * (3.0f - 2.0f * flight);
    const float side = (movingRight ? 1.0f : -1.0f) * (2.0f * smooth - 1.0f);
    m_robot.SetPosition(StepWidth * side, StandingY + 5.2f * hop, 0.0f);
    m_robot.SetRotation({0.0f, FacingCameraYaw + 0.22f * side, 0.0f});

    // 宙では脚をたたみ、着地したら天板に足を着ける。上半身は跳ぶたびに少し上を向く。
    const bool grounded = flight == 0.0f || flight == 1.0f;
    m_robot.Advance(RobotMotion::Idle, delta, 1.0f, -0.36f * side, 0.22f * hop, GroundY, grounded);
}

void GameClearScene::Draw(Camera*) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    if (screen.x <= 0 || screen.y <= 0) {
        return;
    }

    // 足が地面から離れた量を影でも見せるため、現在の骨格で毎フレーム描き直す。
    m_shadows.Capture([this] { m_robot.DrawSunShadow(); });
    const auto layout = GetLayout(screen);
    auto* context = Renderer::GetDeviceContext();
    D3D11_VIEWPORT previous{};
    UINT count = 1;
    context->RSGetViewports(&count, &previous);
    context->RSSetViewports(1, &layout.stage);
    const Vector3 target(0, 9, 0);
    const float aspect = layout.stage.Width / layout.stage.Height;

    // 映像に割ける横幅が狭いときも台座と両側の脚を収める。
    const float distanceScale = (std::max)(1.24f, 1.15f / aspect);
    const Vector3 eye = target + Vector3(-27, 20, -64) * distanceScale;
    Matrix view = DirectX::XMMatrixLookAtLH(eye, target, Vector3::UnitY);
    Matrix projection = DirectX::XMMatrixPerspectiveFovLH(DirectX::XM_PIDIV4, aspect, 1, 10000);
    Renderer::SetViewMatrix(&view);
    Renderer::SetProjectionMatrix(&projection);
    Renderer::SetDepthEnable(true);
    Matrix stand = Matrix::CreateScale(PlinthScale) *
                   Matrix::CreateTranslation(0, GroundY - DisplayPlinthMesh::TopY * PlinthScale, 0);
    Renderer::SetWorldMatrix(&stand);
    m_plinthFinish.SetGPU();
    m_shadows.BindGround();
    m_plinth.Draw();
    m_shadows.UnbindGround();

    LIGHT light{};
    light.Enable = TRUE;
    light.Direction = Vector4(0.6f, -1.0f, 0.7f, 0);
    light.Direction.Normalize();
    light.Diffuse = Color(1.18f, 1.09f, 0.88f, 1);
    light.Ambient = Color(0.58f, 0.65f, 0.64f, 1);
    Renderer::SetLight(light);
    m_robot.DrawCurrentPose();
    context->RSSetViewports(count, &previous);
}

void GameClearScene::DrawUI() {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    if (screen.x <= 0 || screen.y <= 0) {
        return;
    }
    const auto layout = GetLayout(screen);
    const float scale = layout.scale;
    const float fontSize = 42.0f * scale;
    auto* draw = ImGui::GetBackgroundDrawList();

    // 中央揃えには実際に描くサイズで測った文字幅を使う。ウィンドウ幅が変わっても見出しの中心がずれない。
    ImFont* font = GameUIFont::ForSize(fontSize);
    const float headingWidth = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, Text(VictoryTitle)).x;
    draw->AddText(font, fontSize, {(screen.x - headingWidth) * 0.5f, 20 * scale},
                  IM_COL32(255, 223, 157, 255), Text(VictoryTitle));
    const float reportTitleSize = 24 * scale;
    draw->AddText(GameUIFont::ForSize(reportTitleSize), reportTitleSize, layout.report,
                  IM_COL32(231, 237, 227, 255), Text(ReportTitle));

    char damage[64], choices[64];
    std::snprintf(damage, sizeof(damage), Text(DamageFormat), m_report.damage);
    std::snprintf(choices, sizeof(choices), Text(ChoicesFormat), m_report.choices, m_report.skillRank);
    const float firstCardY = layout.report.y + ReportHeadingHeight * scale;
    const float secondCardY = firstCardY + (CardHeight + CardGap) * scale;
    DrawCard({layout.report.x, firstCardY}, layout, IM_COL32(241, 190, 114, 255), WeaponTitle,
             m_report.mainWeapon ? RunWeaponName(*m_report.mainWeapon) : nullptr, damage);
    DrawCard({layout.report.x, secondCardY}, layout, IM_COL32(131, 212, 198, 255), SkillTitle,
             m_report.topSkill ? GetUpgradeDefinition(*m_report.topSkill).name : nullptr, choices);

    const ImVec2 buttonSize(layout.reportWidth, ButtonHeight * scale);
    ImGui::SetNextWindowPos({layout.report.x, secondCardY + (CardHeight + ButtonGap) * scale});
    ImGui::SetNextWindowSize(buttonSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                           ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("GameClearMenu", nullptr, flags);
    ImGui::SetWindowFontScale(scale * 1.2f);
    ImGui::PushFont(GameUIFont::ForSize(ImGui::GetFontSize()));
    const bool pressed = GameMenuButton::Draw(Text(ReturnTitle), buttonSize, true);
    if (m_waitForRelease) {
        m_waitForRelease = ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsKeyDown(ImGuiKey_Space) ||
                           ImGui::IsKeyDown(ImGuiKey_Enter) || ImGui::IsKeyDown(ImGuiKey_KeypadEnter) ||
                           ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown);
    } else if (pressed) {
        GameSettings::PlayMenuSound();
        Game::GetInstance()->ChangeScene(TITLE);
    }
    ImGui::SetItemDefaultFocus();
    ImGui::PopFont();
    ImGui::End();
    ImGui::PopStyleVar();
}

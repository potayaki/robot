/// @file GameClearScene.cpp
/// @brief 6本脚で左右に弾む勝利の動きと、タイトルに戻る操作。
#include "GameClearScene.h"
#include "DisplayPlinthMesh.h"
#include "Game.h"
#include "GameMenuButton.h"
#include "GameSettings.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>

using namespace DirectX::SimpleMath;

namespace {
    constexpr float PlinthScale = 2.75f;
    constexpr float GroundY = 0.0f;
    // PlayerRobotModel の座標は判定球の中心。静止時は足元の10単位上に置く。
    constexpr float StandingY = GroundY + 10.0f;
    constexpr float StepWidth = 3.6f;
    constexpr float BeatSeconds = 0.88f;
    constexpr float FacingCameraYaw = DirectX::XM_PI + 0.25f;
} // namespace

GameClearScene::GameClearScene() {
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
    const Vector3 target(0, 9, 0);
    // 展示台の手前にボタン用の余白を取り、縦長の窓では左右の脚も収まるまでカメラを引く。
    const float distanceScale = (std::max)(1.24f, 1.15f * screen.y / screen.x);
    const Vector3 eye = target + Vector3(-27, 20, -64) * distanceScale;
    Matrix view = DirectX::XMMatrixLookAtLH(eye, target, Vector3::UnitY);
    Matrix projection = DirectX::XMMatrixPerspectiveFovLH(DirectX::XM_PIDIV4, screen.x / screen.y, 1, 10000);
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
}

void GameClearScene::DrawUI() {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    if (screen.x <= 0 || screen.y <= 0) {
        return;
    }
    const float scale = std::clamp((std::min)(screen.x / 660.0f, screen.y / 620.0f), 0.60f, 1.55f);
    const float center = screen.x * 0.5f;
    const auto* heading = reinterpret_cast<const char*>(u8"ゲームクリア");
    const auto fontSize = (std::min)(48.0f * scale, screen.x * 0.13f);
    ImFont* font = ImGui::GetFont();
    const float headingWidth = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, heading).x;
    ImGui::GetBackgroundDrawList()->AddText(font, fontSize, {center - headingWidth * 0.5f, screen.y * 0.08f},
                                            IM_COL32(255, 223, 157, 255), heading);

    // ボタンを画面下部に固定し、縦長の窓でも機体と重ならず決定キーで選べるようにする。
    const ImVec2 buttonSize((std::min)(260.0f * scale, screen.x * 0.84f), 48.0f * scale);
    ImGui::SetNextWindowPos({center, screen.y * 0.93f}, ImGuiCond_Always, {0.5f, 1.0f});
    ImGui::SetNextWindowSize(buttonSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                           ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("GameClearMenu", nullptr, flags);
    ImGui::SetWindowFontScale(scale * 1.2f);
    if (GameMenuButton::Draw(reinterpret_cast<const char*>(u8"タイトルに戻る"), buttonSize, true)) {
        GameSettings::PlayMenuSound();
        Game::GetInstance()->ChangeScene(TITLE);
    }
    ImGui::SetItemDefaultFocus();
    ImGui::End();
    ImGui::PopStyleVar();
}

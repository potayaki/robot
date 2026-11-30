/// @brief 撃破時の残骸と通信ノイズを背景に、戦績と再挑戦の操作を表示する。
#include "ResultScene.h"
#include "DisplayPlinthMesh.h"
#include "Game.h"
#include "GameSettings.h"
#include "LowHealthGlitchStrength.h"
#include "MeshRenderer.h"
#include "PlayerRobotModel.h"
#include "TitleFigureShadows.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace DirectX::SimpleMath;

namespace {
    const char* Text(const char8_t* value) {
        return reinterpret_cast<const char*>(value);
    }

    struct Layout {
        D3D11_VIEWPORT feed;
        ImVec2 panelPosition;
        ImVec2 panelSize;
        float scale;
    };

    // 同じピクセル座標を3D映像とImGuiの枠に使い、縦長の窓では記録を映像の下に置く。
    Layout GetLayout(ImVec2 size) {
        const bool stacked = size.x < size.y * 1.12f;
        const float scale =
            std::clamp((std::min)(size.x / (stacked ? 460.0f : 1050.0f), size.y / 660.0f), 0.70f, 1.40f);
        const float margin = (std::min)({40.0f * scale, size.x * 0.045f, size.y * 0.06f});
        const float width = (std::min)(size.x - 2 * margin, 1400.0f * scale);
        const float left = (size.x - width) * 0.5f;
        const float height = size.y - 2 * margin;
        const float panelWidth = (std::min)(stacked ? width : width * 0.33f, 410.0f * scale);
        const float panelHeight = (std::min)(height * (stacked ? 0.55f : 1.0f), 338.0f * scale);
        const float feedWidth = stacked ? width : width - panelWidth - margin;
        const float feedHeight = stacked ? height - panelHeight - margin : (std::min)(height, 490.0f * scale);
        const float feedY = stacked ? margin : (size.y - feedHeight) * 0.5f;
        const float caption = (std::min)(32.0f * scale, feedHeight * 0.18f);
        return {{left, feedY + caption, (std::max)(1.0f, feedWidth), (std::max)(1.0f, feedHeight - caption),
                 0.0f, 1.0f},
                {stacked ? (size.x - panelWidth) * 0.5f : left + width - panelWidth,
                 stacked ? size.y - margin - panelHeight : (size.y - panelHeight) * 0.5f},
                {panelWidth, panelHeight},
                scale};
    }

    void DrawFeedFrame(const Layout& layout) {
        auto* draw = ImGui::GetBackgroundDrawList();
        const auto& feed = layout.feed;
        const float left = feed.TopLeftX, top = feed.TopLeftY;
        const float right = left + feed.Width, bottom = top + feed.Height;
        const ImU32 frame = IM_COL32(117, 164, 167, 155);
        const float tick = (std::min)({18.0f * layout.scale, feed.Width * 0.1f, feed.Height * 0.1f});
        for (int row = 0; row < 2; ++row) {
            for (int col = 0; col < 2; ++col) {
                const ImVec2 corner(col ? right : left, row ? bottom : top);
                draw->AddLine(corner, {corner.x + (col ? -tick : tick), corner.y}, frame);
                draw->AddLine(corner, {corner.x, corner.y + (row ? -tick : tick)}, frame);
            }
        }
        const float fontSize = 15.0f * layout.scale;
        const float captionY = top - 1.65f * fontSize;
        draw->AddText(ImGui::GetFont(), fontSize, {left, captionY}, IM_COL32(164, 193, 193, 255),
                      Text(u8"最終受信映像"));
        const char* status = Text(u8"通信途絶");
        const float labelWidth = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0, status).x;
        const float statusX = right - labelWidth;
        if (statusX > left + fontSize * 7) {
            draw->AddCircleFilled({statusX - fontSize * 0.7f, captionY + fontSize * 0.53f}, fontSize * 0.20f,
                                  IM_COL32(245, 130, 102, 255));
            draw->AddText(ImGui::GetFont(), fontSize, {statusX, captionY}, IM_COL32(245, 157, 129, 255),
                          status);
        }
    }

    void Stat(const char8_t* label, const char* value) {
        const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
        ImGui::TextColored(ImVec4(0.66f, 0.74f, 0.75f, 1), "%s", Text(label));
        ImGui::SameLine((std::max)(ImGui::GetCursorPosX(), right - ImGui::CalcTextSize(value).x));
        ImGui::TextUnformatted(value);
    }
} // namespace

struct ResultScene::Display {
    /// 台座のローカル座標に収めた撃破時の機体。
    std::unique_ptr<PlayerRobotModel> m_robot;
    /// タイトルと同じ真鍮縁の金属台座。
    MeshRenderer m_plinth;
    /// 天板の材質と、破片の落とす影を描くシェーダー。
    Shader m_finish;
    /// 動かない破片の影は結果に入ったときに一度だけ描く。
    TitleFigureShadows m_shadows;
    /// 台座の斜め手前から見たビュー行列。
    Matrix m_view;
    /// カメラの前方1単位の面に投影した展示全体の範囲。
    Vector2 m_minimum{}, m_maximum{};

    explicit Display(std::unique_ptr<PlayerRobotModel> robot) : m_robot(std::move(robot)) {
        DisplayPlinthMesh mesh;
        m_plinth.Init(mesh);
        m_finish.Create("shader/titleDioramaVS.hlsl", "shader/resultPlinthPS.hlsl");
        if (m_shadows.Init()) {
            m_shadows.Capture([&] { m_robot->DrawWreckageShadow(); });
        }

        m_view = DirectX::XMMatrixLookAtLH(Vector3(15, 21, -31), Vector3::Zero, Vector3::UnitY);
        // 近い破片ほど大きく映るため、透視除算した座標で台座と機体の両方を収める。
        const auto project = [&](const Vector3& position) {
            const auto p = Vector3::Transform(position, m_view);
            return Vector2(p.x / p.z, p.y / p.z);
        };
        m_minimum = m_maximum = project(mesh.GetVertices().front().position);
        const auto include = [&](const Vector3& position) {
            const auto p = project(position);
            m_minimum = Vector2::Min(m_minimum, p);
            m_maximum = Vector2::Max(m_maximum, p);
        };
        for (const auto& vertex : mesh.GetVertices()) {
            include(vertex.position);
        }
        Vector3 low, high;
        if (m_robot->GetWreckageBounds(low, high)) {
            for (float x : {low.x, high.x}) {
                for (float y : {low.y, high.y}) {
                    for (float z : {low.z, high.z}) {
                        include({x, y, z});
                    }
                }
            }
        }
    }

    void Draw(const D3D11_VIEWPORT& viewport) {
        const float aspect = viewport.Width / viewport.Height;
        const Vector2 center = (m_minimum + m_maximum) * 0.5f;
        const Vector2 span = m_maximum - m_minimum;
        constexpr float frameMargin = 1.08f;
        const float halfHeight = 0.5f * frameMargin * (std::max)(span.y, span.x / aspect);
        const float halfWidth = halfHeight * aspect;
        Matrix projection = DirectX::XMMatrixPerspectiveOffCenterLH(
            center.x - halfWidth, center.x + halfWidth, center.y - halfHeight, center.y + halfHeight, 1, 100);
        Renderer::GetDeviceContext()->RSSetViewports(1, &viewport);
        Renderer::SetViewMatrix(&m_view);
        Renderer::SetProjectionMatrix(&projection);
        Renderer::SetDepthEnable(true);
        Matrix world = Matrix::Identity;
        Renderer::SetWorldMatrix(&world);
        m_finish.SetGPU();
        m_shadows.BindGround();
        m_plinth.Draw();
        m_shadows.UnbindGround();

        LIGHT light{};
        light.Enable = TRUE;
        // 台座に映る影と、装甲の明暗が一致するようタイトルの主光源に合わせる。
        light.Direction = Vector4(0.6f, -1.0f, 0.7f, 0);
        light.Direction.Normalize();
        light.Diffuse = Color(1.15f, 1.08f, 0.98f, 1);
        light.Ambient = Color(0.54f, 0.66f, 0.72f, 1);
        Renderer::SetLight(light);
        m_robot->DrawWreckage();
    }
};

ResultScene::ResultScene(const RunResult& result, std::unique_ptr<PlayerRobotModel> wreckage,
                         LowHealthGlitch& glitch, float glitchStartTime)
    : m_result(result), m_glitch(glitch), m_glitchStartTime(glitchStartTime) {
    // 天板の外周には金属の縁が見えるだけの余白を残す。
    if (wreckage &&
        wreckage->PlaceWreckageOnPlinth(DisplayPlinthMesh::TopY, DisplayPlinthMesh::TopRadius * 0.88f)) {
        m_display = std::make_unique<Display>(std::move(wreckage));
    }
}

ResultScene::~ResultScene() = default;

void ResultScene::Update() {
    m_elapsed += GameTime::DeltaSeconds();
}

void ResultScene::Draw(Camera*) {
    const auto size = ImGui::GetIO().DisplaySize;
    if (size.x <= 0 || size.y <= 0) {
        return;
    }
    const auto layout = GetLayout(size);
    auto* context = Renderer::GetDeviceContext();
    D3D11_VIEWPORT original{};
    UINT count = 1;
    context->RSGetViewports(&count, &original);

    if (m_display) {
        m_display->Draw(layout.feed);
    }

    // 撃破時の色ずれが徐々に収まり、待機中も弱い走査線と砂嵐が映像に残る。
    constexpr float settleSeconds = 1.4f;
    const float fade = std::exp(-3.0f * m_elapsed / settleSeconds);
    const float strength = std::lerp(0.45f, PeakLowHealthGlitchStrength, fade);
    const D3D11_VIEWPORT screen{0, 0, size.x, size.y, 0, 1};
    context->RSSetViewports(1, &screen);
    m_glitch.Draw(strength, m_glitchStartTime + m_elapsed);
    context->RSSetViewports(count, &original);
}

void ResultScene::DrawUI() {
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    if (size.x <= 0 || size.y <= 0) {
        return;
    }
    const auto layout = GetLayout(size);
    DrawFeedFrame(layout);
    const float scale = layout.scale;
    ImGui::SetNextWindowPos(layout.panelPosition);
    ImGui::SetNextWindowSize(layout.panelSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10 * scale, 6 * scale});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8 * scale, 7 * scale});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3 * scale);
    constexpr auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                           ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse |
                           ImGuiWindowFlags_NoBackground;
    ImGui::Begin("ResultScreen", nullptr, flags);
    ImGui::SetWindowFontScale(scale * 1.75f);
    ImGui::TextUnformatted(Text(u8"ゲームオーバー"));
    ImGui::SetWindowFontScale(scale);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const int seconds = static_cast<int>(m_result.survivalSeconds);
    char value[48];
    std::snprintf(value, sizeof(value), "%02d:%02d", seconds / 60, seconds % 60);
    Stat(u8"生存時間", value);
    std::snprintf(value, sizeof(value), "%d", m_result.kills);
    Stat(u8"撃破数", value);
    std::snprintf(value, sizeof(value), "%d", m_result.level);
    Stat(u8"到達レベル", value);
    std::snprintf(value, sizeof(value), Text(u8"%d / %d 種類"), m_result.defeatedBossTypes,
                  RunResult::TotalBossTypes);
    Stat(u8"ボス撃破", value);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.83f, 0.82f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.83f, 0.92f, 0.90f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.56f, 0.72f, 0.71f, 1));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.11f, 0.12f, 1));
    if (ImGui::Button(Text(u8"もう一度遊ぶ"), {-1, 42 * scale})) {
        GameSettings::PlayMenuSound();
        Game::GetInstance()->ChangeScene(STAGE1);
    }
    ImGui::PopStyleColor(4);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.18f, 0.20f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.19f, 0.28f, 0.30f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.15f, 0.23f, 0.25f, 1));
    if (ImGui::Button(Text(u8"タイトル"), {-1, 36 * scale})) {
        GameSettings::PlayMenuSound();
        Game::GetInstance()->ChangeScene(TITLE);
    }
    ImGui::PopStyleColor(3);
    ImGui::End();
    ImGui::PopStyleVar(4);
}

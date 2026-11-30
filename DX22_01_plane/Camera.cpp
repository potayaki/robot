/// @file Camera.cpp
/// @brief 自機の追従、ボス登場時の注視、戦闘時の反動と照準の計算。

#include "Renderer.h"
#include "Camera.h"
#include "Application.h"
#include "input.h"
#include "CPlayer.h"
#include "Game.h"
#include "AimCursor.h"
#include "Ground.h"
#include <algorithm>
#include <cmath>
#ifdef _DEBUG
#include "imgui.h"
#endif
using namespace DirectX::SimpleMath;

namespace {
    // ボス登場の時間配分（ゲーム内秒）。中央の0.30秒がボスを正面に捉えておく時間。
    constexpr float RevealEnter = 0.32f;
    constexpr float RevealReturn = 0.48f;
    constexpr float RevealTotal = RevealEnter + 0.30f + RevealReturn;

    float Smooth01(float value) {
        const float t = std::clamp(value, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    void ClearTerrain(const Ground* ground, const Vector3& anchor, Vector3& eye) {
        if (!ground) {
            return;
        }
        const Vector3 offset = eye - anchor;
        const int samples = std::clamp(static_cast<int>(std::ceil(std::hypot(offset.x, offset.z) / 16.0f)), 6, 64);
        for (int i = 1; i <= samples; ++i) {
            const float t = static_cast<float>(i) / samples;
            const Vector3 point = anchor + offset * t;
            const float minY = ground->HeightAt(point.x, point.z) + 7.0f;
            // 視点を上げると途中の点はその t 倍だけ上がる。坂やクレーターの縁に視線が遮られない高さを求める。
            eye.y = (std::max)(eye.y, anchor.y + (minY - anchor.y) / t);
        }
    }
}

//=======================================
//初期化処理
//=======================================
void Camera::Init() {
    m_position = Vector3(0.0f, 20.0f, -50.0f);
    m_target = Vector3(0.0f, 0.0f, 0.0f);
    m_cameraDirection = 3.14f;
    m_shotKickPending = false;
    m_shotRecoilTime = 0.0f;
    EndBossCamera();

    m_width = Application::GetWidth();
}

//=======================================
//更新処理
//=======================================
void Camera::Update() {
    if (m_shotKickPending) {
        // バーストや連射でも1発分を上限にし、新しい反動を照準計算の前に確定する。
        m_shotRecoilTime = ShotRecoilSeconds;
        m_shotKickPending = false;
    } else {
        GameTime::CountDown(m_shotRecoilTime, GameTime::DeltaSeconds());
    }
#ifdef _DEBUG
    SetDebugFreeCamera(false);
#endif
    const float seconds = GameTime::DeltaSeconds();
    // この方位は自機の移動にも使う。登場演出でボスへ振り向く角度は描画と照準にだけ加える。
    if (!IsBossRevealActive()) {
        int orbitInput = 0;
#ifdef _DEBUG
        orbitInput += int(Input::GetKeyPress(VK_K)) - int(Input::GetKeyPress(VK_L));
#endif
        RECT client{};
        POINT cursor{};
        const HWND window = Application::GetWindow();
        if (window && GetClientRect(window, &client) && GetCursorPos(&cursor) && ScreenToClient(window, &cursor)) {
            if (cursor.x >= client.right - m_edgeWidth) {
                ++orbitInput;
            } else if (cursor.x <= m_edgeWidth) {
                --orbitInput;
            }
        }
        m_cameraDirection += static_cast<float>(orbitInput) * m_rotationSpeed * seconds;
    }

    auto* game = Game::GetInstance();
    if (dynamic_cast<Stage1Scene*>(game->GetScene())) {
        const auto players = game->GetObjects<CPlayer>();
        if (!players.empty()) {
            UpdateFollow(players.front()->GetPosition(), seconds);
            return;
        }
    }
    m_position = m_target + Vector3(std::sin(m_cameraDirection) * m_previewRadius, m_previewHeight,
                                    std::cos(m_cameraDirection) * m_previewRadius);
}

void Camera::UpdateFollow(const Vector3& player, float seconds) {
    const Ground* ground = Ground::Current();
    const Vector3 orbit(std::sin(m_cameraDirection), 0, std::cos(m_cameraDirection));
    const float radius = std::hypot(m_followOffset.x, m_followOffset.z);
    // 毎ステップ、自機の少し上を狙って画面下寄りに映す。この追従位置が登場演出の戻り先にもなる。
    m_target = player + Vector3::Up * 8.0f;
    m_position = player + orbit * radius + Vector3::Up * m_followOffset.y;
    ClearTerrain(ground, player, m_position);

    const float rushStep = seconds / (m_rushFraming ? 0.30f : 0.34f);
    m_rushBlend = std::clamp(m_rushBlend + (m_rushFraming ? rushStep : -rushStep), 0.0f, 1.0f);
    GameTime::CountDown(m_revealRemaining, seconds);
    // 臨界減衰のばねの解析解。連続する着弾でも往復振動せず、更新回数で強さが変わらない。
    constexpr float damping = 23.0f;
    m_impactVelocity += m_pendingImpulse * (2.71828f * damping);
    m_pendingImpulse = Vector3::Zero;
    constexpr float maxSpeed = 388.0f;
    const float speed = m_impactVelocity.Length();
    if (speed > maxSpeed) {
        m_impactVelocity *= maxSpeed / speed;
    }
    const Vector3 slope = m_impactVelocity + damping * m_impactTravel;
    const float decay = std::exp(-damping * seconds);
    m_impactTravel = (m_impactTravel + slope * seconds) * decay;
    m_impactVelocity = (m_impactVelocity - slope * (damping * seconds)) * decay;
    constexpr float maxTravel = 6.2f;
    const float travel = m_impactTravel.Length();
    if (travel > maxTravel) {
        const Vector3 outward = m_impactTravel / travel;
        m_impactTravel = outward * maxTravel;
        m_impactVelocity -= outward * (std::max)(0.0f, m_impactVelocity.Dot(outward));
    }
    if (!IsBossRevealActive() && m_rushBlend == 0.0f && m_impactTravel.LengthSquared() < 0.000001f) {
        m_combatOffset = {};
        return;
    }

    ViewPose pose{m_position, m_target};
    // 突進の予告からカメラを最大14%引き、自機の周囲に進路と回避先を映す。
    const float pull = Smooth01(m_rushBlend) * 0.14f;
    pose.eye += (m_position - m_target) * pull;

    if (IsBossRevealActive()) {
        const float elapsed = RevealTotal - m_revealRemaining;
        // blend は自機で0、ボスで1。寄り切ったら1を保ち、最後に移動中の自機へ滑らかに戻す。
        const float blend = Smooth01(elapsed / RevealEnter) * Smooth01(m_revealRemaining / RevealReturn);
        const float yaw = m_cameraDirection + m_revealYawOffset * blend;
        const float distanceToBoss = std::hypot(player.x - m_revealCenter.x, player.z - m_revealCenter.z);
        // 近い大型ボスは全身を入れ、遠くのボスに対してはカメラの踏み込みすぎを防ぐ。
        const float shotRadius = (std::max)(m_revealRadius * 4.8f, distanceToBoss + radius - 255.0f);
        const float orbitRadius = std::lerp(radius * (1.0f + pull), shotRadius, blend);
        const float eyeHeight = std::lerp(pose.eye.y - m_target.y, 8.0f + 0.58f * m_revealRadius, blend);
        pose.target = Vector3::Lerp(m_target, m_revealCenter, blend);
        if (ground) {
            pose.target.y = (std::max)(pose.target.y, ground->HeightAt(pose.target.x, pose.target.z) + 9.0f);
        }
        pose.eye = pose.target + Vector3(std::sin(yaw) * orbitRadius, eyeHeight, std::cos(yaw) * orbitRadius);
    }
    pose.eye += m_impactTravel;
    // 注視点も衝撃の一部に追従させ、カメラが押されても照準の振れを抑える。
    pose.target += m_impactTravel * 0.45f;
    ClearTerrain(ground, pose.target, pose.eye);
    m_combatOffset = {pose.eye - m_position, pose.target - m_target};
}

void Camera::BeginBossReveal(const Vector3& center, float bossRadius) {
    EndBossCamera();
    m_revealCenter = center;
    m_revealRadius = bossRadius;
    const Vector3 towardPlayer = m_target - center;
    const float angle = std::atan2(towardPlayer.x, towardPlayer.z);
    // 角度差を半周以内に収め、背後のボスへ振り向くときにカメラが大回りするのを防ぐ。
    m_revealYawOffset = std::remainder(angle - m_cameraDirection, DirectX::XM_2PI);
    m_revealRemaining = RevealTotal;
}

void Camera::EndBossCamera() {
    m_revealRemaining = 0;
    m_rushFraming = false;
    m_rushBlend = 0;
    m_pendingImpulse = m_impactVelocity = m_impactTravel = Vector3::Zero;
    m_combatOffset = {};
}

void Camera::QueueImpulse(const Vector3& impulse) {
    if (impulse.LengthSquared() > m_pendingImpulse.LengthSquared()) {
        m_pendingImpulse = impulse;
    }
}

void Camera::KickForRushPass(const Vector3& closestBossPosition, float strength) {
    // 水平の画面右方向に投影して、ボスがかすめた側から押す。
    const Vector3 right(-std::cos(m_cameraDirection), 0, std::sin(m_cameraDirection));
    const float side = (m_target - closestBossPosition).Dot(right);
    const float weight = std::clamp(strength, 0.0f, 1.0f);
    QueueImpulse((right * (side < 0 ? -5.4f : 5.4f) + Vector3::Up * 0.65f) * weight);
}

void Camera::KickForMissile(const Vector3& explosion, const Vector3& player, float blastScale) {
    Vector3 away = player - explosion;
    const float distance = away.Length();
    // 370は爆心から自機までの距離で決まるカメラ反動の範囲。爆風のダメージ範囲は CMissile が扱う。
    const float weight = 1.0f - Smooth01(distance / 370.0f);
    if (weight <= 0) {
        return;
    }
    if (distance > 0.001f) {
        away /= distance;
    } else {
        away = Vector3::Up;
    }
    const float amplitude = (std::min)(5.8f, 4.6f * blastScale);
    QueueImpulse(away * (amplitude * weight));
}

#ifdef _DEBUG
void Camera::SetDebugFreeCamera(bool enabled) {
    if (m_debugFreeCamera == enabled) {
        return;
    }
    if (enabled) {
        m_debugSavedPosition = m_position;
        m_debugSavedTarget = m_target;
        m_debugStartingPose = GetViewPose();
        ResetDebugFreeCamera();
    } else {
        m_position = m_debugSavedPosition;
        m_target = m_debugSavedTarget;
    }
    m_debugFreeCamera = enabled;
}

void Camera::ResetDebugFreeCamera() {
    m_position = m_debugStartingPose.eye;
    Vector3 forward = m_debugStartingPose.target - m_debugStartingPose.eye;
    if (forward.LengthSquared() < 0.0001f) {
        forward = Vector3(0, 0, 1);
    }
    forward.Normalize();

    m_debugYawDegrees = DirectX::XMConvertToDegrees(std::atan2(forward.x, forward.z));
    m_debugPitchDegrees = DirectX::XMConvertToDegrees(std::asin(std::clamp(forward.y, -1.0f, 1.0f)));
    ApplyDebugFreeLook();
}

void Camera::ApplyDebugFreeLook() {
    // 真上・真下では注視方向と上方向が重なるため、少し手前で止める。
    m_debugPitchDegrees = std::clamp(m_debugPitchDegrees, -89.0f, 89.0f);
    m_debugYawDegrees = std::remainder(m_debugYawDegrees, 360.0f);
    const float yaw = DirectX::XMConvertToRadians(m_debugYawDegrees);
    const float pitch = DirectX::XMConvertToRadians(m_debugPitchDegrees);
    m_target = m_position +
               Vector3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
}

void Camera::UpdateDebugFreeCamera() {
    if (!m_debugFreeCamera || GetForegroundWindow() != Application::GetWindow()) {
        return;
    }

    // スキル選択や装備詳細のダイアログを操作している間は、視点入力を受け付けない。
    if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) {
        return;
    }
    const ImGuiIO& io = ImGui::GetIO();

    // UI外の右ドラッグだけを視点操作に使う。数値欄やスライダーのドラッグとは分離する。
    if (!io.WantCaptureMouse && !ImGui::IsAnyItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
        constexpr float degreesPerPixel = 0.2f;
        m_debugYawDegrees += io.MouseDelta.x * degreesPerPixel;
        m_debugPitchDegrees -= io.MouseDelta.y * degreesPerPixel;
        ApplyDebugFreeLook();
    }

    if (io.WantCaptureKeyboard || io.WantTextInput || ImGui::IsAnyItemActive()) {
        return;
    }

    Vector3 forward = m_target - m_position;
    forward.Normalize();
    Vector3 right = Vector3(0, 1, 0).Cross(forward);
    right.Normalize();

    Vector3 movement = Vector3::Zero;
    if (Input::GetKeyPress(VK_W)) {
        movement += forward;
    }
    if (Input::GetKeyPress(VK_S)) {
        movement -= forward;
    }
    if (Input::GetKeyPress(VK_D)) {
        movement += right;
    }
    if (Input::GetKeyPress(VK_A)) {
        movement -= right;
    }
    if (Input::GetKeyPress(VK_E)) {
        movement.y += 1.0f;
    }
    if (Input::GetKeyPress(VK_Q)) {
        movement.y -= 1.0f;
    }

    if (movement.LengthSquared() > 0.0001f) {
        // 斜め移動でも同じ速さにする。停止中はDeltaSecondsが0なので実時間を使う。
        movement.Normalize();
        const float speed = m_debugMoveSpeed * (Input::GetKeyPress(VK_SHIFT) ? 3.0f : 1.0f);
        m_position += movement * speed * GameTime::UnscaledDeltaSeconds();
        ApplyDebugFreeLook();
    }
}

void Camera::DrawDebugFreeCameraUI() {
    if (!m_debugFreeCamera) {
        return;
    }
    const auto text = [](const char8_t* value) { return reinterpret_cast<const char*>(value); };

    ImGui::Separator();
    ImGui::TextUnformatted(text(u8"一時停止中：フリーカメラ"));
    ImGui::TextWrapped("%s", text(u8"WASD：移動 / Q・E：下降・上昇 / Shift：高速移動"));
    ImGui::TextWrapped("%s", text(u8"画面上のUIがない場所で右ドラッグ：視点変更。数値でも調整できます。"));

    float position[3] = {m_position.x, m_position.y, m_position.z};
    bool changed = ImGui::DragFloat3(text(u8"カメラ位置"), position, 0.5f, 0, 0, "%.1f");
    if (changed) {
        m_position = Vector3(position[0], position[1], position[2]);
    }

    changed |= ImGui::DragFloat(text(u8"左右の角度"), &m_debugYawDegrees, 0.5f, -180, 180, "%.1f deg",
                                ImGuiSliderFlags_AlwaysClamp);
    changed |= ImGui::DragFloat(text(u8"上下の角度"), &m_debugPitchDegrees, 0.5f, -89, 89, "%.1f deg",
                                ImGuiSliderFlags_AlwaysClamp);
    if (changed) {
        ApplyDebugFreeLook();
    }

    ImGui::SliderFloat(text(u8"カメラ移動速度"), &m_debugMoveSpeed, 5, 500, "%.0f / sec",
                       ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::Button(text(u8"一時停止した時の視点に戻す"))) {
        ResetDebugFreeCamera();
    }
    ImGui::TextDisabled("%s", text(u8"一時停止を解除すると通常の追従カメラに戻ります。"));
    ImGui::Separator();
}
#endif

//=======================================
//描画処理
//=======================================
void Camera::SetCamera(int mode) {
    if (mode == 0) { //３Dカメラ

        // ボス注視や射撃反動を含む、照準計算と共通の視点で描画する。
        Vector3 up = Vector3(0.0f, 1.0f, 0.0f);
        const auto pose = GetViewPose();
        m_viewMatrix = DirectX::XMMatrixLookAtLH(pose.eye, pose.target, up); //左手系

        Renderer::SetViewMatrix(&m_viewMatrix);

        //プロジェクション行列の生成
        constexpr float fieldOfView = AimCursor::FieldOfView; // 照準判定と共通の視野角。

        float aspectRatio = static_cast<float>(Application::GetWidth()) /
                            static_cast<float>(Application::GetHeight()); // アスペクト比
        const float nearPlane = m_nearPlane; // ニアクリップ
        const float farPlane = m_farPlane; // ファークリップ

        //プロジェクション行列の生成
        Matrix projectionMatrix;
        projectionMatrix =
            DirectX::XMMatrixPerspectiveFovLH(fieldOfView, aspectRatio, nearPlane, farPlane); //左手系

        Renderer::SetProjectionMatrix(&projectionMatrix);
    } else if (mode == 1) { //2D
        //ビュー変換行列作成
        Vector3 pos = Vector3(0.0f, 0.0f, -10.0f);
        Vector3 tgt = Vector3(0.0f, 0.0f, 1.0f);
        Vector3 up = Vector3(0.0f, 1.0f, 0.0f);
        m_viewMatrix = DirectX::XMMatrixLookAtLH(pos, tgt, up);
        Renderer::SetViewMatrix(&m_viewMatrix);

        //プロジェクション行列の作成
        float nearPlane = 1.0f;
        const float farPlane = m_uiFarPlane;
        Matrix projectionMatrix = DirectX::XMMatrixOrthographicLH(
            static_cast<float>(Application::GetWidth()), static_cast<float>(Application::GetHeight()),
            nearPlane, farPlane);
        projectionMatrix = DirectX::XMMatrixTranspose(projectionMatrix);
        Renderer::SetProjectionMatrix(&projectionMatrix);
    }
}

//=======================================
//終了処理
//=======================================
void Camera::Uninit() {}

void Camera::SetTarget(DirectX::SimpleMath::Vector3 target) {
    m_target = target;
}

Camera::ViewPose Camera::GetViewPose() const {
    ViewPose pose{m_position, m_target};
#ifdef _DEBUG
    if (m_debugFreeCamera) {
        return pose;
    }
#endif
    pose.eye += m_combatOffset.eye;
    pose.target += m_combatOffset.target;
    if (m_shotRecoilTime <= 0.0f) {
        return pose;
    }
    Vector3 forward = pose.target - pose.eye;
    const float distance = forward.Length();
    if (distance < 0.0001f) {
        return pose;
    }
    forward /= distance;
    Vector3 screenUp = Vector3::UnitY - forward * forward.y;
    if (screenUp.LengthSquared() < 0.0001f) {
        return pose;
    }
    screenUp.Normalize();

    constexpr float pullDistance = 4.0f; // 発射直後の後退量（ワールド単位）。
    constexpr float pitch = DirectX::XMConvertToRadians(0.7f);
    const float remaining = m_shotRecoilTime / ShotRecoilSeconds;
    const float strength = remaining * remaining;
    const float pull = pullDistance * strength;
    pose.eye -= forward * pull;
    pose.target += screenUp * ((distance + pull) * std::tan(pitch) * strength);
    return pose;
}

//-------------------------------------
//マウスレイを取得
//-------------------------------------
AimCursor::Region Camera::GetAimCursor() const {
    const auto mouse = Input::GetMousePosition();
    const auto pose = GetViewPose();
    return AimCursor::Region(pose.eye, pose.target, Vector2(mouse.x, mouse.y),
                             static_cast<float>(Application::GetHeight()));
}

bool Camera::GetMouseRay(DirectX::SimpleMath::Vector3& rayOrigin,
                         DirectX::SimpleMath::Vector3& rayDirection) const {
    const auto mouse = Input::GetMousePosition();

    const float halfWidth = Application::GetWidth() * 0.5f; //ウィンドウ幅の半分
    const float halfHeight = Application::GetHeight() * 0.5f; //ウィンドウ高さの半分

    //-1.0 ～ 1.0 に正規化
    const float ndcX = mouse.x / halfWidth;
    // Y軸はウィンドウ座標と3D空間で上下逆転するため、マイナスをつける
    const float ndcY = mouse.y / halfHeight;

    // 3D空間での視野角とアスペクト比を考慮して、レイの方向を計算する
    constexpr float fov = AimCursor::FieldOfView;
    const float aspect =
        static_cast<float>(Application::GetWidth()) / static_cast<float>(Application::GetHeight());

    const float tanHalfFov = tanf(fov * 0.5f);

    const auto pose = GetViewPose();
    Vector3 forward = pose.target - pose.eye;
    if (forward.LengthSquared() < 0.0001f) {
        return false;
    }
    forward.Normalize();

    Vector3 up(0.0f, 1.0f, 0.0f);
    Vector3 right = up.Cross(forward);
    right.Normalize();

    up = forward.Cross(right);
    up.Normalize();

    // 画面中央 (ndcX=0, ndcY=0) なら真正面 (forward) に飛ぶようになる
    rayDirection = forward + right * (ndcX * aspect * tanHalfFov) + up * (ndcY * tanHalfFov);

    rayDirection.Normalize();
    rayOrigin = pose.eye;

    return true;
}

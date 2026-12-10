/// @file Camera.cpp
/// @brief 自機の追従、ボス登場時の注視、戦闘時の反動と照準の計算。

#include "Renderer.h"
#include "Camera.h"
#include "Application.h"
#include "input.h"
#include "CPlayer.h"
#include "Game.h"
#include "AimCursor.h"
#include "BossFraming.h"
#include "CForestStage.h"
#include "Ground.h"
#include <algorithm>
#include <cmath>
#ifdef _DEBUG
#include "imgui.h"
#endif
using namespace DirectX::SimpleMath;

namespace {
    constexpr float FollowFieldOfView = DirectX::XMConvertToRadians(52.0f);
    constexpr float PresentationFieldOfView = DirectX::XM_PIDIV4;
    // 注視点を機体中心より上に置き、前方の敵が機体に隠れにくい構図にする。
    constexpr float FollowTargetHeight = 20.0f;
    // ボス登場の時間配分（ゲーム内秒）。中央の0.30秒がボスを正面に捉えておく時間。
    constexpr float RevealEnter = 0.32f;
    constexpr float RevealReturn = 0.48f;
    constexpr float RevealTotal = RevealEnter + 0.30f + RevealReturn;
    constexpr float WallLookAhead = 0.28f;
    constexpr float WallHoldTime = 0.18f;

    float Smooth01(float value) {
        const float t = std::clamp(value, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    void ClearTerrain(const Ground* ground, const Vector3& anchor, Vector3& eye) {
        if (!ground) {
            return;
        }
        const Vector3 offset = eye - anchor;
        const int samples =
            std::clamp(static_cast<int>(std::ceil(std::hypot(offset.x, offset.z) / 16.0f)), 6, 64);
        for (int i = 1; i <= samples; ++i) {
            const float t = static_cast<float>(i) / samples;
            const Vector3 point = anchor + offset * t;
            const float minY = ground->HeightAt(point.x, point.z) + 7.0f;
            // 視点を上げると途中の点はその t 倍だけ上がる。坂やクレーターの縁に視線が遮られない高さを求める。
            eye.y = (std::max)(eye.y, anchor.y + (minY - anchor.y) / t);
        }
    }

    // 家屋や門を避ける構図では、機体・ボスに加え、足元の回避経路も同じ透視投影で収める。
    Vector3 FitSubjects(Vector3& eye, Vector3& target, std::span<Collision::Sphere> subjects, float fov,
                        float aspect, const Vector3& previous = {}, float seconds = 0, float weight = 1) {
        Vector3 forward = target - eye;
        if (forward.x * forward.x + forward.z * forward.z < 0.0001f) {
            return previous;
        }
        forward.Normalize();
        Vector3 right = Vector3::Up.Cross(forward);
        right.Normalize();
        const Vector3 up = forward.Cross(right);
        for (auto& subject : subjects) {
            const Vector3 offset = subject.center - eye;
            subject.center = {offset.Dot(right), offset.Dot(up), offset.Dot(forward)};
        }
        const Vector3 shift = BossFraming::Fit(subjects, fov, aspect, previous, seconds);
        const Vector3 pan = (right * shift.x + up * shift.y) * weight;
        eye += pan - forward * (shift.z * weight);
        target += pan;
        return shift;
    }

    float ViewAspect() {
        return static_cast<float>((std::max)(1u, Application::GetWidth())) /
               static_cast<float>((std::max)(1u, Application::GetHeight()));
    }

    // 壁を回る途中のレンズで、両者の球に引いた接線から必要な首振りだけを求める。
    Vector3 KeepActorsInView(const Vector3& eye, Vector3 forward, const Collision::Sphere& player,
                             const Collision::Sphere& boss, float fov) {
        Vector3 right = Vector3::Up.Cross(forward);
        right.Normalize();
        const Vector3 up = forward.Cross(right);
        const auto correction = [&](const Vector3& axis, float tangent) {
            const float limit = std::atan(tangent);
            float low = -DirectX::XM_PI, high = DirectX::XM_PI;
            for (const auto& subject : {player, boss}) {
                const Vector3 offset = subject.center - eye;
                const float side = offset.Dot(axis), depth = offset.Dot(forward);
                const float distance = (std::max)(subject.radius, std::hypot(side, depth));
                const float edge = std::asin(subject.radius / distance);
                const float center = std::atan2(side, depth);
                low = (std::max)(low, center + edge - limit);
                high = (std::min)(high, center - edge + limit);
            }
            const float angle = low <= high ? std::clamp(0.0f, low, high) : (low + high) * 0.5f;
            return std::tan(std::clamp(angle, -0.5f, 0.5f));
        };
        const float tangent = std::tan(fov * 0.5f);
        forward +=
            right * correction(right, tangent * ViewAspect() * 0.8f) + up * correction(up, tangent * 0.68f);
        forward.Normalize();
        return forward;
    }
} // namespace

//=======================================
//初期化処理
//=======================================
void Camera::Init() {
    m_position = Vector3(0.0f, 20.0f, -50.0f);
    m_target = Vector3(0.0f, 0.0f, 0.0f);
    m_cameraDirection = 3.14f;
    m_shotKickPending = false;
    m_shotRecoilTime = 0.0f;
    m_sceneryActive = false;
    m_hasSceneryPose = false;
    m_sceneryOrbit = -1;
    m_bossModel = {};
    EndBossCamera();
    m_verticalFieldOfView = PresentationFieldOfView;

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
    m_verticalFieldOfView = PresentationFieldOfView;
    m_position = m_target + Vector3(std::sin(m_cameraDirection) * m_previewRadius, m_previewHeight,
                                    std::cos(m_cameraDirection) * m_previewRadius);
}

// 先に自機の位置を基準に追従位置を決める。その後で反動やボス戦の構図を加える。
void Camera::UpdateFollow(const Vector3& player, float seconds) {
    const Ground* ground = Ground::Current();
    const Vector3 orbit(std::sin(m_cameraDirection), 0, std::cos(m_cameraDirection));
    const float radius = std::hypot(m_followOffset.x, m_followOffset.z);
    m_verticalFieldOfView = FollowFieldOfView;
    m_target = player + Vector3::Up * FollowTargetHeight;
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

    // 衝撃が重なってもカメラが離れすぎないよう、移動量と外向きの速度を一緒に制限する。
    constexpr float maxTravel = 6.2f;
    const float travel = m_impactTravel.Length();
    if (travel > maxTravel) {
        const Vector3 outward = m_impactTravel / travel;
        m_impactTravel = outward * maxTravel;
        m_impactVelocity -= outward * (std::max)(0.0f, m_impactVelocity.Dot(outward));
    }
    ViewPose pose{m_position, m_target};
    if (m_bossModel.radius == 0.0f && m_rushBlend == 0.0f && m_impactTravel.LengthSquared() < 0.000001f) {
        AvoidScenery(pose, player, ground, seconds);
        m_combatOffset = {pose.eye - m_position, pose.target - m_target};
        return;
    }

    // 突進の予告からカメラを最大14%引き、自機の周囲に進路と回避先を映す。
    const float pull = Smooth01(m_rushBlend) * 0.14f;
    pose.eye += (m_position - m_target) * pull;
    if (m_bossModel.radius > 0.0f) {
        // 通常視点から徐々に引き、登場の寄りからは自機とボスの双方が入る構図へ戻す。
        const float weight = Smooth01((RevealTotal - m_revealRemaining) / RevealEnter);
        m_bossFrameShift = FrameBoss(pose, player, m_bossFrameShift, seconds, weight);
    }

    if (IsBossRevealActive()) {
        const float elapsed = RevealTotal - m_revealRemaining;
        // blend は自機で0、ボスで1。寄り切ったら1を保ち、最後に移動中の自機へ滑らかに戻す。
        const float blend = Smooth01(elapsed / RevealEnter) * Smooth01(m_revealRemaining / RevealReturn);
        m_verticalFieldOfView = std::lerp(FollowFieldOfView, PresentationFieldOfView, blend);
        const float yaw = m_cameraDirection + m_revealYawOffset * blend;
        const float distanceToBoss =
            std::hypot(player.x - m_revealBounds.center.x, player.z - m_revealBounds.center.z);
        // 近い大型ボスは全身を入れ、遠くのボスに対してはカメラの踏み込みすぎを防ぐ。
        const float shotRadius = (std::max)(m_revealBounds.radius * 4.8f, distanceToBoss + radius - 255.0f);
        const Vector3 followArm = pose.eye - pose.target;
        const float orbitRadius = std::lerp(std::hypot(followArm.x, followArm.z), shotRadius, blend);
        const float eyeHeight = std::lerp(followArm.y, 8.0f + 0.58f * m_revealBounds.radius, blend);
        pose.target = Vector3::Lerp(pose.target, m_revealBounds.center, blend);
        if (ground) {
            pose.target.y = (std::max)(pose.target.y, ground->HeightAt(pose.target.x, pose.target.z) + 9.0f);
        }
        pose.eye = pose.target + Vector3(std::sin(yaw) * orbitRadius, eyeHeight, std::cos(yaw) * orbitRadius);
    }
    pose.eye += m_impactTravel;
    // 注視点も衝撃の一部に追従させ、カメラが押されても照準の振れを抑える。
    pose.target += m_impactTravel * 0.45f;
    if (m_bossModel.radius > 0.0f && !IsBossRevealActive()) {
        // 尾根を越すため視点が上がると、手前のボスが画面下へ切れる場合がある。
        // 補正後の画角で再度2体を収め、各段階で実際の2本の視線を地表から離す。
        constexpr int maxTerrainRefits = 5;
        for (int pass = 0;; ++pass) {
            const float previousHeight = pose.eye.y;
            ClearTerrain(ground, player, pose.eye);
            ClearTerrain(ground, m_bossModel.center, pose.eye);
            if (pose.eye.y <= previousHeight + 0.01f || pass >= maxTerrainRefits) {
                break;
            }
            FrameBoss(pose, player, Vector3::Zero, 0.0f, 1.0f);
        }
    } else {
        ClearTerrain(ground, pose.target, pose.eye);
    }
    AvoidScenery(pose, player, ground, seconds);
    m_combatOffset = {pose.eye - m_position, pose.target - m_target};
}

Vector3 Camera::FrameBoss(ViewPose& pose, const Vector3& player, const Vector3& previousShift, float seconds,
                          float weight) const {
    std::array<Collision::Sphere, 2> subjects{{{player, 23}, m_bossModel}};
    return FitSubjects(pose.eye, pose.target, subjects, FollowFieldOfView, ViewAspect(), previousShift,
                       seconds, weight);
}

// 森が視線を塞ぐときは、障害物と自機までの見通しを調べてカメラの位置を補正する。
void Camera::AvoidScenery(ViewPose& pose, const Vector3& player, const Ground* ground, float seconds) {
    const CForestStage* forest = CForestStage::Current();
    if (!forest) {
        m_sceneryActive = false;
        m_hasSceneryPose = false;
        m_sceneryOrbit = -1;
        return;
    }
    const bool reveal = IsBossRevealActive();
    const bool returningToFight = reveal && m_revealRemaining <= RevealReturn;
    const float revealBlend = reveal ? Smooth01((RevealTotal - m_revealRemaining) / RevealEnter) *
                                           Smooth01(m_revealRemaining / RevealReturn)
                                     : 0.0f;
    // 登場の寄りでは実際に映している主役を守り、開けた場所でのアップはそのまま使う。
    const Collision::Sphere lead{Vector3::Lerp(player, m_revealBounds.center, revealBlend),
                                 std::lerp(23.0f, m_revealBounds.radius, revealBlend)};
    const Collision::Sphere boss =
        reveal && !returningToFight ? Collision::Sphere{lead.center, 0} : m_bossModel;

    // 直前の位置が使えるときだけ移動先を予測する。瞬間移動や登場演出の寄りを速度として外挿しない。
    const bool continuous =
        m_hasSceneryPose && Vector3::DistanceSquared(m_lastSceneryPlayer, player) < 40.0f * 40.0f;
    const auto forecast = [&](Vector3 delta) {
        if (!continuous || seconds <= 0.0f || (reveal && !returningToFight)) {
            return Vector3::Zero;
        }
        delta *= WallLookAhead / seconds;
        const float extent = delta.Length();
        return extent > 65.0f ? delta * (65.0f / extent) : delta;
    };
    const Vector3 playerTravel = forecast(player - m_lastSceneryPlayer);
    const Vector3 eyeTravel = forecast(pose.eye - m_lastDesiredEye);
    m_lastSceneryPlayer = player;
    m_lastDesiredEye = pose.eye;
    const bool moving = eyeTravel.LengthSquared() + playerTravel.LengthSquared() > 0.25f;
    const auto obstruction = [&](const ViewPose& shot, bool ahead = false) {
        return forest->ScoreCameraObstruction(shot.eye + (ahead ? eyeTravel : Vector3::Zero),
                                              lead.center + (ahead ? playerTravel : Vector3::Zero),
                                              lead.radius, boss.center, boss.radius, ground);
    };
    const float initialScore = obstruction(pose);
    bool clear = initialScore == 0 && (!moving || obstruction(pose, true) == 0);
    if (returningToFight && clear) {
        // 演出がまだ見通せても、復帰先に門があればボスのアップから直接、壁手前の戦闘構図へ戻す。
        ViewPose combat{m_position, m_target};
        FrameBoss(combat, player, m_bossFrameShift, 0.0f, 1.0f);
        clear =
            forest->ScoreCameraObstruction(combat.eye, player, 23.0f, boss.center, boss.radius, ground) == 0;
    }
    if (clear && !m_sceneryActive) {
        m_sceneryPose = pose;
        m_hasSceneryPose = true;
        return;
    }
    const ViewPose previous = continuous ? m_sceneryPose : pose;
    // レンズ位置と視線角を別々に制限し、壁の左右の構図が入れ替わっても1ステップで飛び越えない。
    const auto advance = [&](const ViewPose& goal) {
        if (!continuous) {
            return goal;
        }
        const float follow = 1.0f - std::exp(-9.0f * seconds);
        const Vector3 offset = goal.eye - previous.eye;
        const float move = (returningToFight ? 1250.0f : reveal ? 760.0f : 330.0f) * seconds;
        const Vector3 eye =
            previous.eye + offset * (std::min)(follow, move / (std::max)(0.001f, offset.Length()));
        Vector3 from = previous.target - previous.eye, to = goal.target - goal.eye;
        const float focus = std::lerp(from.Length(), to.Length(), follow);
        from.Normalize();
        to.Normalize();
        const float maxTurn = DirectX::XMConvertToRadians(reveal ? 155.0f : 105.0f) * seconds;
        const auto turnToward = [&](const Vector3& direction, float fraction) {
            Vector3 axis = from.Cross(direction);
            if (axis.LengthSquared() < 0.00000001f) {
                return from;
            }
            axis.Normalize();
            const float angle = std::acos(std::clamp(from.Dot(direction), -1.0f, 1.0f));
            return Vector3::TransformNormal(
                from, Matrix::CreateFromAxisAngle(axis, (std::min)(angle * fraction, maxTurn)));
        };
        Vector3 direction = turnToward(to, follow);
        if (!reveal && boss.radius > 0.0f) {
            direction = turnToward(
                KeepActorsInView(eye, direction, {player, 23.0f}, boss, m_verticalFieldOfView), 1.0f);
        }
        return ViewPose{eye, eye + direction * focus};
    };
    const auto save = [&](const ViewPose& shot) {
        pose = shot;
        m_sceneryPose = shot;
        m_hasSceneryPose = true;
        m_sceneryActive = true;
    };

    // 遮る物が一瞬消えただけで元に戻すと、柱の縁で視点が左右に揺れる。見通せた時間をここで数える。
    m_sceneryClearTime = clear ? m_sceneryClearTime + seconds : 0.0f;
    if (clear && (m_sceneryClearTime >= WallHoldTime || m_sceneryOrbit < 0)) {
        const auto returning = advance(pose);
        if (obstruction(returning) == 0) {
            if (Vector3::DistanceSquared(returning.eye, pose.eye) +
                    Vector3::DistanceSquared(returning.target, pose.target) <
                0.25f) {
                m_sceneryActive = false;
                m_sceneryOrbit = -1;
                m_sceneryPose = pose;
                m_hasSceneryPose = true;
            } else {
                save(returning);
            }
            return;
        }
    }

    const Vector3 arm = pose.eye - pose.target;
    const float yaw = returningToFight ? m_cameraDirection : std::atan2(arm.x, arm.z);
    const Vector3 back(std::sin(yaw), 0, std::cos(yaw));
    const Vector3 side(back.z, 0, -back.x);
    std::array<Collision::Sphere, 8> world{};
    size_t count = 0;
    const Collision::Sphere focus = returningToFight ? Collision::Sphere{player, 23.0f} : lead;
    world[count++] = focus;
    if (boss.radius > 0.0f) {
        world[count++] = boss;
    }
    if (!reveal || returningToFight) {
        // 前後の斜め移動も含めて、実際に歩ける地面が画面内に入る位置から見渡す。
        constexpr std::array<Vector2, 6> lanes{
            {{-75, 0}, {75, 0}, {-50, 65}, {50, 65}, {-50, -65}, {50, -65}}};
        for (const auto& lane : lanes) {
            Vector3 point = forest->ConstrainMovement(player, player + side * lane.x + back * lane.y, 10.0f);
            point.y = (ground ? ground->HeightAt(point.x, point.z) : player.y - 10.0f) + 8.0f;
            // 前方には敵が立つ高さも残し、クエスト表示の下から接近を見分けられるようにする。
            const bool forwardLane = lane.y < 0.0f;
            world[count++] = {point + Vector3::Up * (forwardLane ? 17.0f : 0.0f), forwardLane ? 23.0f : 6.0f};
        }
    }
    const float aspect = ViewAspect();

    struct Orbit {
        float yaw, pitch;
    };

    // まず入力の方位に沿った斜め上の視点を試す。壁際・角では左右にも回り込める。
    constexpr std::array<Orbit, 20> orbits{{{0, 32},   {0, 44},   {0, 56},   {26, 35},  {-26, 35},
                                            {26, 48},  {-26, 48}, {48, 36},  {-48, 36}, {48, 50},
                                            {-48, 50}, {66, 38},  {-66, 38}, {66, 54},  {-66, 54},
                                            {82, 44},  {-82, 44}, {0, 69},   {42, 66},  {-42, 66}}};
    const auto candidate = [&](int index) {
        const auto& orbit = orbits[index];
        const float heading = yaw + DirectX::XMConvertToRadians(orbit.yaw);
        const float pitch = DirectX::XMConvertToRadians(orbit.pitch);
        const Vector3 boom(std::sin(heading) * std::cos(pitch), std::sin(pitch),
                           std::cos(heading) * std::cos(pitch));
        const float distance = reveal && !returningToFight ? (std::max)(175.0f, focus.radius * 4.8f) : 175.0f;
        ViewPose shot{focus.center + boom * distance, focus.center};

        // 見切れを直すためにカメラを引いた後、その位置を地面の上へ持ち上げると画角が変わる。必要な間だけ再調整する。
        for (int pass = 0; pass < 3; ++pass) {
            auto subjects = world;
            const Vector3 headroom =
                pass == 0 && !reveal && boss.radius == 0 ? Vector3(0, 12, 0) : Vector3::Zero;
            FitSubjects(shot.eye, shot.target, std::span(subjects).first(count),
                        returningToFight ? FollowFieldOfView : m_verticalFieldOfView, aspect, headroom);
            const float y = shot.eye.y;
            ClearTerrain(ground, focus.center, shot.eye);
            if (boss.radius > 0) {
                ClearTerrain(ground, boss.center, shot.eye);
            }
            if (shot.eye.y - y < 0.02f) {
                break;
            }
        }
        return shot;
    };
    m_sceneryReselect -= seconds;
    int selected = m_sceneryOrbit;
    const ViewPose retained = selected >= 0 ? candidate(selected) : pose;
    const float retainedScore = selected >= 0 ? obstruction(retained) : initialScore;
    ViewPose best = retained;
    float bestScore = retainedScore;
    // 同等の候補が左右にある場合は直前の側を優先する。遮られた場合は待たずに選び直す。
    if (selected < 0 || bestScore > 0 || m_sceneryReselect <= 0.0f) {
        float lowestCost = FLT_MAX;
        for (int index = 0; index < static_cast<int>(orbits.size()); ++index) {
            const ViewPose shot = index == m_sceneryOrbit ? retained : candidate(index);
            const float blocked = index == m_sceneryOrbit ? retainedScore : obstruction(shot);
            const float ahead = moving ? obstruction(shot, true) : blocked;
            const ViewPose passage{Vector3::Lerp(previous.eye, shot.eye, 0.35f), shot.target};
            const float via = continuous ? obstruction(passage) : 0.0f;

            // 今の位置で遮られる候補に最大の罰点を付ける。見通しが同程度なら先の移動や回り込みの小さい側を選ぶ。
            const float cost =
                blocked * 1000.0f + ahead * 35.0f + via * 14.0f +
                Vector3::Distance(lead.center, shot.eye) / 280.0f +
                Vector3::Distance(previous.eye, shot.eye) / 420.0f + std::abs(orbits[index].yaw) / 70.0f +
                std::abs(orbits[index].pitch - 41.0f) / 80.0f - (index == m_sceneryOrbit ? 0.35f : 0.0f);
            if (cost < lowestCost) {
                lowestCost = cost;
                selected = index;
                best = shot;
                bestScore = blocked;
            }
        }
        m_sceneryReselect = WallHoldTime;
    }
    m_sceneryOrbit = selected;
    auto next = advance(best);
    if (continuous && obstruction(next) > obstruction(previous)) {
        // 候補への直線が柱を横切るときは、その場で視線を変えながら少し上へ逃がす。
        ViewPose above = best;
        above.eye = previous.eye + Vector3::Up * 90.0f;
        const auto rising = advance(above);
        if (obstruction(rising) < obstruction(next)) {
            next = rising;
        }
    }
    save(next);
}

void Camera::BeginBossReveal(const Collision::Sphere& revealBounds, const Collision::Sphere& modelBounds) {
    EndBossCamera();
    m_revealBounds = revealBounds;
    m_bossModel = modelBounds;
    const Vector3 towardPlayer = m_target - revealBounds.center;
    const float angle = std::atan2(towardPlayer.x, towardPlayer.z);
    // 角度差を半周以内に収め、背後のボスへ振り向くときにカメラが大回りするのを防ぐ。
    m_revealYawOffset = std::remainder(angle - m_cameraDirection, DirectX::XM_2PI);
    m_revealRemaining = RevealTotal;
}

void Camera::EndBossCamera() {
    // 生存中の撃破では最後の戦闘構図から追従へ戻す。死亡・シーン切替時は即座に解除する。
    const auto* player =
        (m_bossModel.radius > 0.0f || m_sceneryActive) ? Game::GetInstance()->FindPlayer() : nullptr;
    if (player && player->GetHp() > 0) {
        m_sceneryPose = {m_position + m_combatOffset.eye, m_target + m_combatOffset.target};
        m_hasSceneryPose = true;
        m_sceneryActive = true;
        m_sceneryClearTime = 0.25f;
    } else {
        m_sceneryActive = false;
        m_sceneryOrbit = -1;
        m_combatOffset = {};
    }
    m_verticalFieldOfView = FollowFieldOfView;
    m_revealRemaining = 0;
    m_rushFraming = false;
    m_rushBlend = 0;
    m_bossModel = {};
    m_bossFrameShift = Vector3::Zero;
    m_pendingImpulse = m_impactVelocity = m_impactTravel = Vector3::Zero;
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

        float aspectRatio = static_cast<float>(Application::GetWidth()) /
                            static_cast<float>(Application::GetHeight()); // アスペクト比
        const float nearPlane = m_nearPlane; // ニアクリップ
        const float farPlane = m_farPlane; // ファークリップ

        //プロジェクション行列の生成
        Matrix projectionMatrix;
        projectionMatrix =
            DirectX::XMMatrixPerspectiveFovLH(m_verticalFieldOfView, aspectRatio, nearPlane, farPlane); //左手系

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

// 描画と照準が同じ視点を使えるよう、演出による補正を含めた位置と注視点を返す。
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
                             static_cast<float>(Application::GetHeight()), m_verticalFieldOfView);
}

bool Camera::GetMouseRay(DirectX::SimpleMath::Vector3& rayOrigin,
                         DirectX::SimpleMath::Vector3& rayDirection) const {
    const auto mouse = Input::GetMousePosition();

    const float halfWidth = Application::GetWidth() * 0.5f; //ウィンドウ幅の半分
    const float halfHeight = Application::GetHeight() * 0.5f; //ウィンドウ高さの半分

    // 入力側で画面の中心が原点、上が正の座標に直してある。縦横を半分の大きさで割ると、画面端が ±1 になる。
    const float ndcX = mouse.x / halfWidth;
    const float ndcY = mouse.y / halfHeight;

    // 3D空間での視野角とアスペクト比を考慮して、レイの方向を計算する
    const float aspect =
        static_cast<float>(Application::GetWidth()) / static_cast<float>(Application::GetHeight());

    const float tanHalfFov = tanf(m_verticalFieldOfView * 0.5f);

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

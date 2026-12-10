/// @file PlayerRobotModel.cpp
/// @brief プレイヤーのロボット表示、足のIK、死亡時の分解表示。

#include "PlayerRobotModel.h"
#include "Ground.h"

#include <algorithm>
#include <cstddef>
#include <iostream>
#include <iterator>

#ifdef _DEBUG
#include "imgui.h"
#endif

using namespace DirectX::SimpleMath;

namespace {
    RobotSpiderIK::HeightAt CurrentGroundHeight() {
        if (const auto* ground = Ground::Current()) {
            return [ground](float x, float z) { return ground->HeightAt(x, z); };
        }
        return {};
    }

    constexpr float RobotScale = 0.025f; // 素材全体をゲーム内サイズへ変換する倍率。
    constexpr float LowerBodyScale = 1.40f; // 腰と6本脚だけを拡大。上半身の大きさは保つ。
    constexpr float PlayerCollisionRadius = 10.0f; // 判定の中心から底面までモデルを下げる量。
    constexpr unsigned BoneBufferSlot = 6; // playerRobotVS.hlslのregister(b6)に対応する番号。
    constexpr float BarrelRecoverySeconds = 0.16f; // 発射から復座するまでの秒数。
    constexpr float BarrelKickSeconds = 0.025f; // 最大後退量に達するまでの秒数。
    constexpr float BarrelStroke = 80.0f; // 最大後退量（モデル単位、ワールドでは2）。
    constexpr float MuzzleLightSeconds = 0.075f; // 火炎に照らされた銃身の照り返しが消えるまでの秒数。

    Matrix ToDirectX(const aiMatrix4x4& matrix) {
        // Assimpは列ベクトル、SimpleMathは行ベクトルなので転置して渡す。
        return Matrix(matrix.a1, matrix.b1, matrix.c1, matrix.d1, matrix.a2, matrix.b2, matrix.c2, matrix.d2,
                      matrix.a3, matrix.b3, matrix.c3, matrix.d3, matrix.a4, matrix.b4, matrix.c4, matrix.d4);
    }

    aiMatrix4x4 ToAssimp(const Matrix& matrix) {
        return aiMatrix4x4(matrix._11, matrix._21, matrix._31, matrix._41, matrix._12, matrix._22, matrix._32,
                           matrix._42, matrix._13, matrix._23, matrix._33, matrix._43, matrix._14, matrix._24,
                           matrix._34, matrix._44);
    }
} // namespace

PlayerRobotModel::SkinnedVertex PlayerRobotModel::MakeVertex(const RobotAnimationRig::Vertex& source) {
    SkinnedVertex vertex{};
    vertex.vertex.position = Vector3(source.position.x, source.position.y, source.position.z);
    vertex.vertex.normal = Vector3(source.normal.x, source.normal.y, source.normal.z);
    vertex.vertex.uv = Vector2(source.uv.x, source.uv.y);
    vertex.vertex.color = Color(1, 1, 1, 1); // 白を掛け、テクスチャ本来の色を使う。
    vertex.bone = source.node;
    return vertex;
}

void PlayerRobotModel::Init() {
    Uninit();

    std::string error; // 素材の読込に失敗した場合の説明。
    if (!m_rig.Load("assets/model/Player", error)) {
        std::cerr << "Player robot: " << error << '\n';
        return;
    }

    // 頂点が持つ骨番号はシェーダーの配列の添字になる。モデルの骨数が配列に入らない場合は描画の準備を中断する。
    if (m_rig.GetMatrices().size() > MaxBones) {
        return;
    }

    // 先に下半身を拡大し、IKが使う脚の長さと基準接地点にも同じ倍率を反映する。
    m_rig.SetLowerBodyScale(LowerBodyScale);
    m_ikReady = m_spiderIK.Init(m_rig);
    if (!m_ikReady) {
        std::cerr << "Player six-leg IK could not find the expected joints.\n";
    }

    // FBX内の画像参照は配布フォルダと一致しないため、付属のBase Colorを直接指定する。
    if (!m_albedo.Load("assets/model/Player/Textures/T_Mech_Base_Color.png")) {
        return;
    }

    std::vector<SkinnedVertex> vertices; // 各パーツの頂点を1本の描画バッファにまとめる。
    for (const auto& part : m_rig.GetParts()) {
        for (const auto& source : part.vertices) {
            vertices.push_back(MakeVertex(source));
        }
    }
    m_vertices.Create(vertices);
    m_vertexCount = static_cast<unsigned>(vertices.size());

    // 頂点内のバイト位置は構造体から求める。項目のサイズを変更しても数字の修正が不要になる。
    D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,
         offsetof(SkinnedVertex, vertex) + offsetof(VERTEX_3D, position), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,
         offsetof(SkinnedVertex, vertex) + offsetof(VERTEX_3D, normal), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
         offsetof(SkinnedVertex, vertex) + offsetof(VERTEX_3D, color), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0,
         offsetof(SkinnedVertex, vertex) + offsetof(VERTEX_3D, uv), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDINDICES", 0, DXGI_FORMAT_R32_UINT, 0, offsetof(SkinnedVertex, bone),
         D3D11_INPUT_PER_VERTEX_DATA, 0}};

    if (FAILED(Renderer::CreateVertexShader(m_vertexShader.GetAddressOf(), m_layout.GetAddressOf(), layout,
                                            static_cast<unsigned>(std::size(layout)),
                                            "shader/playerRobotVS.hlsl"))) {
        return;
    }

    if (FAILED(Renderer::CreatePixelShader(m_pixelShader.GetAddressOf(), "shader/litTexturePS.hlsl"))) {
        return;
    }

    // 通常・展示・影は従来のシェーダーのまま描く。
    Renderer::CreatePixelShader(m_hitPixelShader.GetAddressOf(), "shader/playerArmorHitPS.hlsl");

    if (!Renderer::CreateConstantBuffer(sizeof(PoseBuffer), m_boneBuffer.GetAddressOf())) {
        return;
    }

    m_ready = true;
}

void PlayerRobotModel::Advance(RobotMotion motion, float deltaSeconds, float playbackRate, float upperBodyYaw,
                               float upperBodyPitch, float groundY, bool grounded, bool procedural) {
    if (!m_ready || deltaSeconds <= 0.0f) {
        return;
    }

    const bool useIK = m_ikReady && procedural;
    const bool holdPose = procedural && !m_ikReady && !grounded;

    // 手続き的に脚を動かす間はリグの基準を待機姿勢にし、足先の接地点は後段の IK で合わせる。
    m_rig.Update(useIK ? RobotMotion::Idle : motion, deltaSeconds, playbackRate, upperBodyYaw, upperBodyPitch,
                 holdPose);

    if (useIK) {
        m_spiderIK.Update(m_rig, deltaSeconds, ToAssimp(GetWorldMatrix()), groundY, grounded,
                          CurrentGroundHeight());
    } else {
        // 素材のアニメーションをプレビューした後は、古い接地点を使わずIKを再開する。
        m_spiderIK.Reset();
    }

    // IKで確定した姿勢に毎回上書きし、歩行・ジャンプ中にも銃身の後退が蓄積しないようにする。
    for (size_t side = 0; side < m_barrelRecovery.size(); ++side) {
        GameTime::CountDown(m_barrelRecovery[side], deltaSeconds);
        const float remaining = m_barrelRecovery[side];
        const float elapsed = BarrelRecoverySeconds - remaining;
        const float returnRatio = remaining / (BarrelRecoverySeconds - BarrelKickSeconds);
        const float strokeRatio =
            elapsed < BarrelKickSeconds ? elapsed / BarrelKickSeconds : returnRatio * returnRatio;
        m_rig.ApplyBarrelRecoil(side, BarrelStroke * strokeRatio);
    }
}

bool PlayerRobotModel::TryGetNextMuzzle(Vector3& position) const {
    const auto& mount = m_rig.GetGuns()[m_nextGun];
    if (!m_ready || mount.top < 0) {
        return false;
    }
    // 骨から求めた銃口はまだ機体の中の座標。自機の向き・位置・倍率を反映してから弾の発射位置に渡す。
    const auto local = mount.Muzzle(m_rig.GetMatrices()[mount.top]);
    position = Vector3::Transform(Vector3(local.x, local.y, local.z), GetWorldMatrix());
    return true;
}

bool PlayerRobotModel::TryGetLeakSite(unsigned int site, Vector3& position, Vector3& outward) const {
    if (!m_ready || m_debris.IsActive()) {
        return false;
    }
    const auto* armor = m_rig.FindNodeTransform("Top_M");
    if (!armor) {
        return false;
    }

    // Player.fbx の LOD0 上で選んだ左右の肩と背面パネルの縁。位置と面法線は Top_M のローカル座標。
    struct Socket {
        Vector3 position;
        Vector3 normal;
    };

    static constexpr Socket sockets[] = {
        {{173.01f, -263.08f, -208.14f}, {0, -0.337f, -0.942f}},
        {{173.01f, -263.08f, 208.14f}, {0, -0.337f, 0.942f}},
        {{111.76f, -422.11f, -124.54f}, {0, -0.866f, -0.5f}},
        {{111.76f, -422.11f, 124.54f}, {0, -0.866f, 0.5f}},
    };
    const auto& socket = sockets[site % std::size(sockets)];
    const Matrix armorWorld = ToDirectX(*armor) * GetWorldMatrix();
    position = Vector3::Transform(socket.position, armorWorld);
    outward = Vector3::TransformNormal(socket.normal, armorWorld);
    outward.Normalize();
    return true;
}

void PlayerRobotModel::OnGunFired() {
    m_barrelRecovery[m_nextGun] = BarrelRecoverySeconds;
    m_nextGun = 1 - m_nextGun;
}

#ifdef _DEBUG
void PlayerRobotModel::DrawIKDebugUI() {
    if (!m_ready || !m_ikReady || m_debris.IsActive()) {
        return;
    }

    using Limits = RobotSpiderIK::TuningLimits; // 内部の入力チェックと同じ上下限を使用する。
    const auto text = [](const char8_t* value) {
        return reinterpret_cast<const char*>(value); // ImGuiへUTF-8文字列を渡す。
    };
    auto tuning = m_spiderIK.m_settings; // そのフレームの編集内容。変更後にまとめてIKへ渡す。
    bool changed = false; // スライダーや初期化ボタンで値が変更されたか。
    const auto slider = [&](const char8_t* label, float& value, float low, float high,
                            const char* format = "%.2f") {
        changed |= ImGui::SliderFloat(text(label), &value, low, high, format, ImGuiSliderFlags_AlwaysClamp);
    };

    ImGui::PushID("SpiderIK");
    ImGui::Separator();
    ImGui::TextUnformatted(text(u8"6本脚のIK調整"));

    slider(u8"歩幅", tuning.strideLength, Limits::MinStrideLength, Limits::MaxStrideLength, "%.1f");
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", text(u8"同じ足の着地から次の着地までの希望距離。大きくすると大股になります。"
                                     u8"脚の長さに合う範囲で調整してください。"));
    }

    slider(u8"足の開き", tuning.stanceWidth, Limits::MinStanceWidth, Limits::MaxStanceWidth);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip(
            "%s", text(u8"大きいほど足先を外へ広げます。1.00が素材の元の接地幅です。停止中も反映されます。"));
    }

    slider(u8"足を上げる高さ", tuning.stepHeight, Limits::MinStepHeight, Limits::MaxStepHeight);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", text(u8"一歩の途中で足を持ち上げる高さです。接地中の足の位置は変えません。"));
    }

    if (ImGui::TreeNode(text(u8"胴体の姿勢"))) {
        slider(u8"左右", tuning.bodyRight, -Limits::MaxBodyShift, Limits::MaxBodyShift);
        slider(u8"前後", tuning.bodyForward, -Limits::MaxBodyShift, Limits::MaxBodyShift);
        slider(u8"腰の高さ", tuning.bodyHeight, Limits::MinBodyHeight, Limits::MaxBodyHeight);

        const float maxDegrees = DirectX::XMConvertToDegrees(Limits::MaxBodyAngle);
        const auto angle = [&](const char8_t* label, float& radians) {
            changed |= ImGui::SliderAngle(text(label), &radians, -maxDegrees, maxDegrees, text(u8"%.1f度"),
                                          ImGuiSliderFlags_AlwaysClamp);
        };
        angle(u8"前後の傾き", tuning.bodyRotation.x);
        angle(u8"左右の旋回", tuning.bodyRotation.y);
        angle(u8"左右の傾き", tuning.bodyRotation.z);
        if (ImGui::Button(text(u8"胴体の姿勢を戻す"))) {
            tuning.bodyRight = 0.0f;
            tuning.bodyForward = 0.0f;
            tuning.bodyHeight = RobotSpiderIK::Settings{}.bodyHeight;
            tuning.bodyRotation = {};
            changed = true;
        }
        ImGui::TreePop();
    }

    if (ImGui::TreeNode(text(u8"足先の位置"))) {
        ImGui::Combo(text(u8"操作する脚"), &m_debugLeg,
                     text(u8"右後脚\0右中脚\0右前脚\0左後脚\0左中脚\0左前脚\0"));
        auto& offset = tuning.footOffsets[m_debugLeg];
        slider(u8"左右", offset.x, -Limits::MaxFootShift, Limits::MaxFootShift);
        slider(u8"前後", offset.z, -Limits::MaxFootShift, Limits::MaxFootShift);
        slider(u8"持ち上げ", offset.y, 0.0f, Limits::MaxFootLift);
        if (ImGui::Button(text(u8"この足先を戻す"))) {
            offset = {};
            changed = true;
        }
        ImGui::TreePop();
    }

    if (ImGui::Button(text(u8"IK設定を初期値に戻す"))) {
        tuning = RobotSpiderIK::Settings{};
        changed = true;
    }

    if (changed) {
        // 時間を進めず骨行列だけ作り直し、一時停止中の姿勢にも反映する。
        m_spiderIK.ApplySettings(m_rig, tuning, CurrentGroundHeight());
    }

    ImGui::TextWrapped("%s",
                       text(u8"変更は実行中のみ有効です。胴体と足先の姿勢は一時停止中も調整できます。"));
    if (m_spiderIK.GetContactError() > Limits::ContactWarningDistance) {
        ImGui::TextWrapped("%s",
                           text(u8"脚の届く範囲を超えています。歩幅や胴体と足先の位置を調整してください。"));
    }
    ImGui::PopID();
}
#endif

void PlayerRobotModel::BeginBreakApart(const Vector3& position, float facingYaw) {
    if (!m_ready || m_debris.IsActive()) {
        return;
    }

    // 照準と歩行を含む「今の姿勢」を、ワールド座標の破片へ焼き付ける。
    SetPosition(position);
    SetRotation({0.0f, facingYaw, 0.0f});
    const Ground* ground = Ground::Current();
    const float groundY =
        ground ? ground->HeightAt(position.x, position.z) : position.y - PlayerCollisionRadius;
    m_debris.Start(m_rig, ToAssimp(GetWorldMatrix()), groundY);
    if (!m_debris.IsActive()) {
        return;
    }

    // 破片ごとの姿勢も骨と同じバッファ経由で描くため、シェーダーへ渡せる行列数を確認する。
    if (m_debris.GetMatrices().size() > MaxBones) {
        m_debris.Reset();
        return;
    }

    std::vector<SkinnedVertex> vertices;
    vertices.reserve(m_debris.GetVertices().size());
    for (const auto& vertex : m_debris.GetVertices()) {
        vertices.push_back(MakeVertex(vertex));
    }
    m_debrisVertices.Create(vertices);
}

void PlayerRobotModel::AdvanceBreakApart(float deltaSeconds) {
    m_debris.Update(deltaSeconds, CurrentGroundHeight());
}

void PlayerRobotModel::PrepareResultWreckage(const Vector3& position, float facingYaw) {
    BeginBreakApart(position, facingYaw);
    m_debris.FinishRecording(CurrentGroundHeight());
}

bool PlayerRobotModel::PlaceWreckageOnPlinth(float topY, float usableRadius) {
    return m_debris.PlaceOnPlinth(topY, usableRadius);
}

bool PlayerRobotModel::GetWreckageBounds(Vector3& minimum, Vector3& maximum) const {
    aiVector3D low, high;
    if (!m_debris.GetRecordedBounds(low, high)) {
        return false;
    }
    minimum = Vector3(low.x, low.y, low.z);
    maximum = Vector3(high.x, high.y, high.z);
    return true;
}

void PlayerRobotModel::RestoreBody() {
    if (!m_debris.IsActive()) {
        return;
    }

    m_debris.Reset();
    m_debrisVertices = VertexBuffer<SkinnedVertex>{};
    m_spiderIK.Reset();
    m_barrelRecovery = {};
}

Matrix PlayerRobotModel::GetWorldMatrix() const {
    // 素材の足元はY=0、正面は-Z。判定の底面まで下げ、ゲームの+Zへ正面を合わせる。
    // m_Rotationは脚側の向き。照準へ向ける上半身の回転は骨行列にだけ加える。
    const auto scale = Matrix::CreateScale(RobotScale);
    const auto rotation = Matrix::CreateRotationY(m_rotation.y + DirectX::XM_PI);
    const auto translation = Matrix::CreateTranslation(m_position - Vector3(0, PlayerCollisionRadius, 0));
    return scale * rotation * translation;
}

const std::vector<aiMatrix4x4>& PlayerRobotModel::CurrentPose() const {
    return m_debris.IsActive() ? m_debris.GetMatrices() : m_rig.GetMatrices();
}

void PlayerRobotModel::Draw(Camera* cam) {
    Draw(cam, 0);
}

void PlayerRobotModel::Draw(Camera* cam, float hitFlash) {
    if (!m_ready || !cam) {
        return;
    }

    cam->SetCamera();
    DrawTexturedGeometry(CurrentPose(), std::clamp(hitFlash, 0.0f, 1.0f));
}

void PlayerRobotModel::DrawCurrentPose() {
    if (m_ready) {
        DrawTexturedGeometry(CurrentPose());
    }
}

void PlayerRobotModel::DrawWreckage() {
    if (m_debris.IsActive()) {
        DrawTexturedGeometry(m_debris.GetRecordedMatrices());
    }
}

void PlayerRobotModel::DrawWreckageShadow() {
    if (m_debris.IsActive()) {
        Renderer::GetDeviceContext()->PSSetShader(nullptr, nullptr, 0);
        DrawGeometry(m_debris.GetRecordedMatrices());
    }
}

void PlayerRobotModel::DrawTexturedGeometry(const std::vector<aiMatrix4x4>& pose, float hitFlash) {
    Renderer::SetUV(0, 0, 1, 1); // テクスチャ全体を使用する。

    MATERIAL material{};
    material.Diffuse = Color(1, 1, 1, 1);
    material.TextureEnable = TRUE;
    Renderer::SetMaterial(material);
    // 被弾の強さが残り、発光用シェーダーも使える間だけ装甲を光らせる。発光が終われば通常の材質で描く。
    const bool flash = hitFlash > 0.0f && m_hitPixelShader;
    auto* context = Renderer::GetDeviceContext();
    context->PSSetShader(flash ? m_hitPixelShader.Get() : m_pixelShader.Get(), nullptr, 0);
    m_albedo.SetGPU();
    DrawGeometry(pose, flash ? hitFlash : 0.0f);
    if (flash) {
        context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
    }
}

void PlayerRobotModel::DrawSunShadow() {
    if (!m_ready) {
        return;
    }

    Renderer::GetDeviceContext()->PSSetShader(nullptr, nullptr, 0);
    DrawGeometry(CurrentPose());
}

void PlayerRobotModel::DrawGeometry(const std::vector<aiMatrix4x4>& pose, float hitFlash) {
    // 破片の骨行列はワールド座標を含むので、本体だけにワールド変換を適用する。
    const bool broken = m_debris.IsActive();
    Matrix world = broken ? Matrix::Identity : GetWorldMatrix();
    Renderer::SetWorldMatrix(&world);

    // 使用しない骨は単位行列にしてから、現在の本体または破片の姿勢をGPUへ送る。
    PoseBuffer buffer;
    buffer.hitFlash.x = hitFlash;
    for (size_t index = 0; index < pose.size(); ++index) {
        buffer.bones[index] = ToDirectX(pose[index]).Transpose();
    }

    // 銃身の復座時計を共用し、左右の砲口と照り返しを同じフレームで切り替える。
    if (!broken) {
        for (size_t side = 0; side < buffer.muzzleLights.size(); ++side) {
            const float age = BarrelRecoverySeconds - m_barrelRecovery[side];
            const auto& mount = m_rig.GetGuns()[side];
            if (age >= MuzzleLightSeconds || mount.top < 0) {
                continue;
            }
            const auto& top = pose[mount.top];

            // 発光源を砲口の少し前へ置き、開口部と隣の装甲に暖色を返す。
            const auto source = mount.Muzzle(top) + mount.Axis(top) * (1.25f / RobotScale);
            const Vector3 position = Vector3::Transform(Vector3(source.x, source.y, source.z), world);
            const float strength = 1.0f - age / MuzzleLightSeconds;
            buffer.muzzleLights[side] = Vector4(position.x, position.y, position.z, strength);
        }
    }

    auto context = Renderer::GetDeviceContext();
    context->UpdateSubresource(m_boneBuffer.Get(), 0, nullptr, &buffer, 0, 0);
    ID3D11Buffer* bones = m_boneBuffer.Get();
    context->VSSetConstantBuffers(BoneBufferSlot, 1, &bones);
    context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
    context->IASetInputLayout(m_layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // 破片は分解した時点で頂点の持つ番号を付け直している。送った行列が指す頂点バッファも同じ種類に切り替える。
    if (broken) {
        m_debrisVertices.SetGPU();
    } else {
        m_vertices.SetGPU();
    }
    context->Draw(m_vertexCount, 0);

    // 次に別のモデルを描くときへ、機体専用の骨バッファを持ち越さない。
    bones = nullptr;
    context->VSSetConstantBuffers(BoneBufferSlot, 1, &bones);
}

void PlayerRobotModel::Uninit() {
    // CPU側の姿勢と、GPU側の描画資源をまとめて解放する。
    m_ready = false;
    m_ikReady = false;
    m_nextGun = 0;
    m_barrelRecovery = {};
    m_spiderIK = RobotSpiderIK{};
    m_vertexCount = 0;
    m_rig = RobotAnimationRig{};
    m_debris.Reset();
    m_vertices = VertexBuffer<SkinnedVertex>{};
    m_debrisVertices = VertexBuffer<SkinnedVertex>{};
    m_albedo = Texture{};
    m_vertexShader.Reset();
    m_pixelShader.Reset();
    m_hitPixelShader.Reset();
    m_layout.Reset();
    m_boneBuffer.Reset();
}

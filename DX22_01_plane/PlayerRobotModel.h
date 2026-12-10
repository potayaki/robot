/// @file PlayerRobotModel.h
/// @brief プレイヤーのロボット表示、足のIK、死亡時の分解表示。

#pragma once
#include "Object.h"
#include "RobotAnimationRig.h"
#include "RobotDebris.h"
#include "RobotSpiderIK.h"
#include "Texture.h"
#include "VertexBuffer.h"

// プレイヤー専用の表示。本体の移動・HP・当たり判定はCPlayerが引き続き管理する。
class PlayerRobotModel : public Object {
    /// playerRobotVS.hlslのBones配列と同じ上限。
    static constexpr size_t MaxBones = 128;

    /// playerRobotVS.hlsl の b6。左右の発光源は xyz がワールド座標、w が強さ。
    struct PoseBuffer {
        // 頂点が持つ骨番号でこの配列を引くと、そのパーツに対応する姿勢の行列が得られる。
        std::array<DirectX::SimpleMath::Matrix, MaxBones> bones;
        std::array<DirectX::SimpleMath::Vector4, 2> muzzleLights{};

        /// 被弾発光の強さ（x、0～1）。残りは定数バッファの16バイト境界に合わせる。
        DirectX::SimpleMath::Vector4 hitFlash{};
    };

    struct SkinnedVertex {
        /// 位置・法線・色・UVをまとめた描画用頂点。
        VERTEX_3D vertex;

        /// この頂点が追従する骨番号。硬い機体なので1頂点につき1本。
        unsigned bone;
    };

    /// 素材の骨格と現在の姿勢。上半身の照準回転も管理する。
    RobotAnimationRig m_rig;

    /// 次の通常射撃で使う銃身。0が左、1が右。
    size_t m_nextGun = 0;

    /// 左右それぞれの銃身が元の位置に戻るまでの時間（秒）。
    std::array<float, 2> m_barrelRecovery{};

    /// 6本脚の足運び・接地・胴体の揺れ。
    RobotSpiderIK m_spiderIK;

    /// IKに必要な関節を取得できたか。失敗時は素材のアニメーションを使う。
    bool m_ikReady = false;
#ifdef _DEBUG
    /// IK調整で足先を操作する脚番号。右後・右中・右前・左後・左中・左前の順。
    int m_debugLeg = 0;
#endif
    /// 死亡時に分離した各部品の姿勢と動き。
    RobotDebris m_debris;

    /// 通常の機体の頂点を保持するGPUバッファ。
    VertexBuffer<SkinnedVertex> m_vertices;

    /// 死亡時の姿勢を焼き付けた破片の頂点。
    VertexBuffer<SkinnedVertex> m_debrisVertices;

    /// 機体と破片に共通のベースカラー画像。
    Texture m_albedo;

    /// 骨行列で頂点を動かすシェーダー。
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;

    /// テクスチャと光から色を計算するシェーダー。
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;

    /// 被弾時だけ装甲面とその縁へ朱色を重ねるシェーダー。
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_hitPixelShader;

    /// SkinnedVertexの各項目をGPUへ伝える定義。
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_layout;

    /// 毎フレーム更新する骨行列の定数バッファ。
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_boneBuffer;

    /// 1回の描画で使用する頂点数。本体と破片で共通。
    unsigned m_vertexCount = 0;

    /// 素材と描画資源が揃い、更新・描画できるか。
    bool m_ready = false;

    static SkinnedVertex MakeVertex(const RobotAnimationRig::Vertex& source);
    DirectX::SimpleMath::Matrix GetWorldMatrix() const;

    /// ステージの機体とその影に使う、現在の本体または破片の姿勢。
    const std::vector<aiMatrix4x4>& CurrentPose() const;

    /// 指定した骨・破片の行列をGPUへ送り、本体または破片を描く。
    void DrawGeometry(const std::vector<aiMatrix4x4>& pose, float hitFlash = 0);

    /// 機体の材質とテクスチャを適用して指定した姿勢を描く。
    void DrawTexturedGeometry(const std::vector<aiMatrix4x4>& pose, float hitFlash = 0);

public:
    /// 機体の骨格と材質を読み込み、歩行用の脚の情報と GPU の描画バッファを準備する。
    void Init() override;

    /// 機体の姿勢はプレイヤーの移動が決まった後で更新するため、ここでは時間を進めない。
    void Update() override {} // CPlayerが決めた移動方向と経過秒数でAdvanceを呼ぶ。

    // deltaSecondsは前回からの経過秒。proceduralがtrueなら素材の歩行ではなくIKで足を動かす。
    void Advance(RobotMotion motion, float deltaSeconds, float playbackRate, float upperBodyYaw,
                 float upperBodyPitch, float groundY, bool grounded, bool procedural = true);
    /// 照準・足のIK・反動を反映した次の銃口位置（ワールド座標）を取得する。
    bool TryGetNextMuzzle(DirectX::SimpleMath::Vector3& position) const;

    /// 上部装甲の漏電位置と外向き単位法線をワールド座標で返す。左右の肩・背面の4点を巡回する。
    bool TryGetLeakSite(unsigned int site, DirectX::SimpleMath::Vector3& position,
                        DirectX::SimpleMath::Vector3& outward) const;
    /// 実際に撃った側だけ反動を開始し、次の通常射撃を反対側へ切り替える。
    void OnGunFired();
    void BeginBreakApart(const DirectX::SimpleMath::Vector3& position, float facingYaw);
    void AdvanceBreakApart(float deltaSeconds);

    /// 現在の姿勢から分解を始め、展示に使う瞬間の破片を記録する。
    void PrepareResultWreckage(const DirectX::SimpleMath::Vector3& position, float facingYaw);

    /// 記録した破片を台座ローカル座標へ移し、各部品を指定高さの天板に置く。
    bool PlaceWreckageOnPlinth(float topY, float usableRadius);

    /// 結果の構図に使う全破片の範囲。台座への配置後は台座ローカル座標。
    bool GetWreckageBounds(DirectX::SimpleMath::Vector3& minimum,
                           DirectX::SimpleMath::Vector3& maximum) const;
    /// 結果画面が設定したビュー・射影行列で、撃破時の破片を描く。
    void DrawWreckage();

    /// 結果に映るのと同じ破片姿勢を、照明視点の深度マップへ描く。
    void DrawWreckageShadow();
    void RestoreBody(); // DebugでHPを戻した場合も、素材を再読込せず元の機体へ戻す。
#ifdef _DEBUG
    void DrawIKDebugUI(); // Skill Debugから呼び、一時停止中も足の配置を調整する。
#endif
    /// 指定カメラから通常の装甲色で描く。被弾演出の強さを渡したい場合は下の引数付き版を使う。
    void Draw(Camera* cam) override;

    /// 戦闘中の機体を描く。hitFlashは実際の被弾から時間で減衰する強さ（0～1）。
    void Draw(Camera* cam, float hitFlash);

    /// 勝利画面など、呼び出し側が設定したビュー・射影行列で現在の骨格を描く。
    void DrawCurrentPose();

    /// 呼び出し側で設定した太陽のビュー・射影行列を使って深度を描く。
    void DrawSunShadow();

    /// 破片・脚の追跡・骨格をリセットし、次の機体を読み込む前に描画資源を解放する。
    void Uninit() override;
};

/// @file Game.h
/// @brief シーン、オブジェクトの生存期間、更新順序、描画順序の管理。

#pragma once
#include <iostream>
#include <memory>
#include "Object.h"
#include "TestCube.h"
#ifdef _DEBUG
#include "CollisionDebugDraw.h"
#endif
#include "TestPlane.h"
#include "TestModel.h"
#include "Renderer.h"
#include "SkyEnvironment.h"
#include "LowHealthGlitch.h"
#include "FinalVictorySequence.h"
#include "TitleScene.h"
#include "Stage1Scene.h"
#include "ResultScene.h"
#include "TestCube.h"

enum SceneName {
    TITLE,
    STAGE1,
    RESULT,
    GAME_CLEAR
};

class CPlayer;
class EnemyDeath;

class Game {
private:
    static void FlushObjects(); // 更新終了後に、削除・追加待ちのオブジェクトを反映する。
    /// ゲームインスタンス
    static Game* m_instance;

    /// シーン
    Scene* m_scene;

    /// 次フレームの更新前に反映するシーン遷移先。
    SceneName m_nextScene = TITLE;

    /// UI・オブジェクトの実行中にシーンを破棄しないための予約フラグ。
    bool m_sceneChangePending = false;

    /// 最終撃破から戦闘画面で勝利を告げ、クリア画面へ移るまでの進行。
    FinalVictorySequence m_finalVictory;

    /// シーン読み込みにかかった時間を次フレームの生存時間に加算しない。
    bool m_skipNextElapsed = false;

    /// 死亡時に確定した今回のプレイ記録。
    RunResult m_result;

    /// 記録を確定済みで、死亡演出を再生しているか。
    bool m_gameOver = false;

    /// 死亡演出を再生した経過秒数。
    float m_deathElapsed = 0.0f;
    void ApplySceneChange();
    void CaptureGameOver(CPlayer* player);
    void AnnounceFinalVictory();

    // カメラ
    /// 通常の追従視点とデバッグ用の視点を管理するカメラ。
    Camera m_camera;

    /// HP低下時に画面へ加えるノイズ演出。
    LowHealthGlitch m_lowHealthGlitch;

    /// 昼夜・天候と、それに合わせた空・照明。
    SkyEnvironment m_sky;

    // テストオブジェクト
    /// 地面表示の確認用モデル。
    TestPlane m_plane;

    /// このオブジェクトの見た目を描画するモデル。
    TestModel m_model;

    /// オブジェクトのリスト
    std::vector<std::unique_ptr<Object>> m_objects;

    /// 追加待ちリスト
    std::vector<std::unique_ptr<Object>> m_addObjects;

    /// オブジェクトのリスト
    std::vector<std::unique_ptr<Object>> m_uis;

    /// 追加待ちリスト
    std::vector<std::unique_ptr<Object>> m_addUIs;

#ifdef _DEBUG
    /// 当たり判定を線や球で表示するデバッグ描画処理。
    CollisionDebugDraw m_collisionDebug;

    /// 当たり判定のデバッグ表示を有効にするか。
    bool m_showCollision = false;
#endif

public:
    Game(); // コンストラクタ
    ~Game(); // デストラクタ

    /// 一時停止を除いた実測の経過秒数。
    double m_gameTime = 0.0;

    /// 描画・入力・UIとカメラを準備し、最初のタイトル画面を作る。
    static void Init(); // 初期化
    /// 前回からの実時間（秒）を受け取り、戦闘・演出の進行とそのフレームのUIを更新する。
    static void Update(double elapsedSeconds); // 更新
    /// 現在のシーン、機体や敵、半透明の効果、UIを順に描いて画面を表示する。
    static void Draw(); // 描画
    /// シーンや共用の描画資源を先に片付け、UI・入力と描画デバイスを終了する。
    static void Uninit(); // 終了処理

    static Game* GetInstance();

    /// 現在のシーンで更新対象になったプレイヤーを返す。生成待ち・破棄済みなら nullptr。
    CPlayer* FindPlayer() const;

    Camera* GetCamera() {
        return &m_camera;
    }

    void ChangeScene(SceneName sName); //シーンの変更
    /// 戦闘を終了し、最後のボスの死亡演出と勝利表示を順に再生する。
    void FinishStageAfterDefeat(EnemyDeath* death);

    bool IsFinishingStage() const {
        return m_finalVictory.IsActive();
    }

#ifdef _DEBUG
    /// デバッグ用のシーン移動メニュー。モーダル内で選択した場合は元のポップアップも閉じる。
    static void DrawDebugSceneMenu(bool insideModal = false);
#endif

    void DeleteAllObject(); //オブジェクトをすべて削除

    //オブジェクトを追加する(テンプレート関数
    template <typename T> T* AddObject() {
        T* pt = new T;
        m_instance->m_addObjects.emplace_back(pt);
        pt->Init(); //初期化
        return pt;
    }

    // UIを追加したその場で初期化し、描画対象の一覧には更新の区切りで反映する。
    template <typename T> T* AddUI() {
        T* pt = new T;
        m_instance->m_addUIs.emplace_back(pt);
        pt->Init(); //初期化
        return pt;
    }

    //オブジェクトを追加する
    template <typename T> std::vector<T*> GetObjects(bool includePending = false) {
        std::vector<T*> res;
        for (auto& a : m_instance->m_objects) {
            //dybamiccastで型をチェック
            if (T* derivedObj = dynamic_cast<T*>(a.get())) {
                res.emplace_back(derivedObj);
            }
        }

        // スポーン上限の確認時は、同じ更新中に追加された個体も数える。
        if (includePending) {
            for (auto& a : m_instance->m_addObjects) {
                if (T* derivedObj = dynamic_cast<T*>(a.get())) {
                    res.emplace_back(derivedObj);
                }
            }
        }
        return res;
    }

    Scene* GetScene() {
        return m_scene;
    }
};

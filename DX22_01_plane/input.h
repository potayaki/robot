/// @file input.h
/// @brief キーボード、マウス、ゲームパッドの入力状態と振動。

#pragma once
#include <d3d11.h> // DirectX11を使うためのヘッダーファイル
#include <DirectXMath.h> // DirextXの数学関連のヘッダーファイル
#include <Windows.h>
#include <Xinput.h> //XInputを使うためのヘッダーファイル
#pragma comment(lib, "xinput.lib") //XInputを使うために必要

#define XINPUT_A 0x1000
#define XINPUT_B 0x2000
#define XINPUT_X 0x4000
#define XINPUT_Y 0x8000
#define XINPUT_UP 0x0001
#define XINPUT_DOWN 0x0002
#define XINPUT_LEFT 0x0004
#define XINPUT_RIGHT 0x0008
#define XINPUT_START 0x0010
#define XINPUT_BACK 0x0020
#define XINPUT_LEFT_THUMB 0x0040 //左スティック押し込み
#define XINPUT_RIGHT_THUMB 0x0080 //右スティック押し込み
#define XINPUT_LEFT_SHOULDER 0x0100 //L
#define XINPUT_RIGHT_SHOULDER 0x0200 //R

#define VK_0 0x30
#define VK_1 0x31
#define VK_2 0x32
#define VK_3 0x33
#define VK_4 0x34
#define VK_5 0x35
#define VK_6 0x36
#define VK_7 0x37
#define VK_8 0x38
#define VK_9 0x39
#define VK_A 0x41
#define VK_B 0x42
#define VK_C 0x43
#define VK_D 0x44
#define VK_E 0x45
#define VK_F 0x46
#define VK_G 0x47
#define VK_H 0x48
#define VK_I 0x49
#define VK_J 0x4A
#define VK_K 0x4B
#define VK_L 0x4C
#define VK_M 0x4D
#define VK_N 0x4E
#define VK_O 0x4F
#define VK_P 0x50
#define VK_Q 0x51
#define VK_R 0x52
#define VK_S 0x53
#define VK_T 0x54
#define VK_U 0x45
#define VK_V 0x56
#define VK_W 0x57
#define VK_X 0x58
#define VK_Y 0x59
#define VK_Z 0x5A

class Input {
private:
    //自身のインスタンス
    /// システム全体で共有するインスタンス。
    static Input* m_instance;

    //キー入力情報を保存する変数
    /// 今回の更新で取得した全キーの押下状態。
    BYTE m_keyState[256];

    /// 前回のキー状態。押した瞬間・離した瞬間の判定に使用する。
    BYTE m_previousKeyState[256];

    //コントローラー入力情報を保存する変数
    /// 今回取得したゲームパッドのボタンとスティック状態。
    XINPUT_STATE m_controllerState;

    /// 前回のゲームパッド状態。入力の変化を判定する。
    XINPUT_STATE m_previousControllerState;

    /// 振動継続時間をカウントする変数
    float m_vibrationTime;

    /// マウスの座標を保存する変数
    static POINT m_mousePosition;

public:
    //Input(); //コンストラクタ
    //~Input(); //デストラクタ
    static void Create(); //作成
    /// マウス・キー・コントローラーの状態を読み、振動を止めるまでの実時間を進める。
    static void Update();
    static void ConsumeTriggers(); // 同じ描画フレーム内の2回目以降は押下イベントを繰り返さない。 //更新
    static void Release(); //解放

    // 移動のように押し続ける操作には Press、メニューを一度だけ開く操作には Trigger を使う。
    //キー入力
    static bool GetKeyPress(int key); //プレス(押している間ずっと)
    static bool GetKeyTrigger(int key); //トリガー(押し始めた時)
    static bool GetKeyRelease(int key); //リリース(押し終わった時)

    //アナログスティック(コントローラー)
    static DirectX::XMFLOAT2 GetLeftAnalogStick(void);
    static DirectX::XMFLOAT2 GetRightAnalogStick(void);

    //トリガー(コントローラー)
    static float GetLeftTrigger(void);
    static float GetRightTrigger(void);

    //ボタン入力(コントローラー)
    static bool GetButtonPress(WORD btn); //プレス(押している間ずっと)
    static bool GetButtonTrigger(WORD btn); //トリガー(押し始めた時)
    static bool GetButtonRelease(WORD btn); //リリース(押し終わった時)

    //振動(コントローラー)
    // seconds は振動を続ける実時間（秒）。既定値は 1/60 秒。
    // powor は左右のモーターに共通の強さ（0～1）。
    static void SetVibration(float seconds = 1.0f / 60.0f, float powor = 1);

    //マウスの座標を取得する関数
    static DirectX::XMFLOAT2 GetMousePosition();
};

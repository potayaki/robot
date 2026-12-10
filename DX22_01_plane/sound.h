/// @file sound.h
/// @brief WAV音声の読込、XAudio2による再生と停止。

#pragma once

#include <xaudio2.h>

// サウンドファイル
typedef enum {
    SOUND_LABEL_BGM000 = 0, // サンプルBGM
    //SOUND_LABEL_BGM001,		// サンプルBGM
    //SOUND_LABEL_SE000,		// サンプルSE
    //SOUND_LABEL_SE001,		// サンプルSE

    SOUND_LABEL_MAX,
} SOUND_LABEL;

class Sound {
private:
    // パラメータ構造体
    typedef struct {
        LPCSTR filename; // 音声ファイルまでのパスを設定
        bool bLoop; // trueでループ。通常BGMはtrue、SEはfalse。
    } PARAM;

    /// 音声ごとのファイル名とループ再生の設定。
    PARAM m_param[SOUND_LABEL_MAX] = {
        {"asset/BGM/sample000.wav", true}, // サンプルBGM（ループさせるのでtrue設定）
        //		{"asset/BGM/○○○.wav", true},	// サンプルBGM
        //		{"asset/SE/○○○.wav", false},  		// サンプルSE（ループしないのでfalse設定）
        //		{"asset/SE/○○○.wav", false},		// サンプルSE

    };

    /// 音声の読込・再生を管理するXAudio2エンジン。
    IXAudio2* m_pXAudio2 = NULL;
    /// 全音声をまとめて出力するマスターボイス。
    IXAudio2MasteringVoice* m_pMasteringVoice = NULL;
    /// 音声ごとの再生状態を持つソースボイス。
    IXAudio2SourceVoice* m_pSourceVoice[SOUND_LABEL_MAX];
    /// 音声ごとのサンプリング周波数やチャンネル数。ボイスを作るときに使う。
    WAVEFORMATEXTENSIBLE m_wfx[SOUND_LABEL_MAX];
    /// 再生するサンプルの位置・長さ・ループ設定を XAudio2 に渡すバッファ。
    XAUDIO2_BUFFER m_buffer[SOUND_LABEL_MAX];
    /// WAVから読み込んだ音声サンプルの領域。
    BYTE* m_dataBuffer[SOUND_LABEL_MAX];

    // WAV は種類別のブロック（チャンク）に分かれている。位置を探してから必要な分だけ読む。
    HRESULT FindChunk(HANDLE, DWORD, DWORD&, DWORD&);
    HRESULT ReadChunkData(HANDLE, void*, DWORD, DWORD);

public:
    // ゲームループ開始前に呼び出すサウンドの初期化処理
    /// XAudio2 を起動し、登録済み WAV の形式と再生サンプルを読み込む。
    HRESULT Init(void);

    // ゲームループ終了後に呼び出すサウンドの解放処理
    /// 再生を止めてボイスを破棄し、WAV のサンプルに確保したメモリを解放する。
    void Uninit(void);

    // 引数で指定したサウンドを再生する
    void Play(SOUND_LABEL label);

    // 引数で指定したサウンドを停止する
    void Stop(SOUND_LABEL label);

    // 引数で指定したサウンドの再生を再開する
    void Resume(SOUND_LABEL label);
};

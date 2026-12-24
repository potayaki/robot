/// @brief タイトル設定の保存、表示オプション、ゲーム音声の再生とミックス。

#include "GameSettings.h"
#include "Application.h"
#include "GameMenuButton.h"
#include "Renderer.h"
#include "imgui.h"
#include <ShlObj.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <xaudio2.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>
#include <wrl/client.h>

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace {
    struct Options {
        int volume = 70;
        int music = 75;
        int frameLimit = 60;
        bool vsync = true;
        bool msaa4x = true;
        bool fullscreen = true;
    };

    Options options;
    std::filesystem::path file;
    bool dirty = false;
    bool saveError = false;

    std::filesystem::path SettingsPath() {
        PWSTR folder = nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder))) {
            return {};
        }
        std::filesystem::path path = std::filesystem::path(folder) / L"RobotSurvivor" / L"settings.ini";
        CoTaskMemFree(folder);
        return path;
    }

    void ReadSettings() {
        std::ifstream input(file);
        for (std::string line; std::getline(input, line);) {
            const size_t equals = line.find('=');
            if (equals == std::string::npos) {
                continue;
            }

            // 等号の左を設定名、右を整数として読み、値の途中に別の文字があればその行を飛ばす。
            const std::string_view name(line.data(), equals);
            const char* last = line.data() + line.size();
            int value = 0;
            const auto result = std::from_chars(line.data() + equals + 1, last, value);
            if (result.ec != std::errc{} || result.ptr != last) {
                continue;
            }
            if (name == "volume" && value >= 0 && value <= 100) {
                options.volume = value;
            }
            if (name == "music" && value >= 0 && value <= 100) {
                options.music = value;
            }
            if (name == "frameLimit" && (value == 30 || value == 60 || value == 120)) {
                options.frameLimit = value;
            }
            if (name == "vsync" && (value == 0 || value == 1)) {
                options.vsync = value != 0;
            }
            if (name == "msaa4x" && (value == 0 || value == 1)) {
                options.msaa4x = value != 0;
            }
            if (name == "fullscreen" && (value == 0 || value == 1)) {
                options.fullscreen = value != 0;
            }
        }
    }

    void SaveSettings() {
        if (!dirty) {
            return;
        }
        // 保存が最後まで成功した場合だけ、変更ありと保存失敗の印を両方消す。途中の失敗では次に保存を試せる。
        saveError = true;
        if (file.empty()) {
            return;
        }
        std::error_code error;
        std::filesystem::create_directories(file.parent_path(), error);
        if (error) {
            return;
        }

        // 異常終了時に以前の設定を失わないよう、書き終えたファイルを一度で置き換える。
        auto temp = file;
        temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
        std::ofstream out(temp, std::ios::trunc);
        out << "volume=" << options.volume << "\nmusic=" << options.music
            << "\nframeLimit=" << options.frameLimit << "\nvsync=" << options.vsync
            << "\nfullscreen=" << options.fullscreen << "\nmsaa4x=" << options.msaa4x << '\n';
        out.close();
        if (!out ||
            !MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            std::filesystem::remove(temp, error);
            return;
        }
        dirty = saveError = false;
    }

    // LAMEのInfo/Xingタグに記録された元の長さを使い、圧縮時の余白だけを除く。
    void TrimMp3Padding(const wchar_t* path, size_t blockAlign, std::vector<BYTE>& pcm) {
        std::ifstream input(std::filesystem::path(path), std::ios::binary);
        std::array<BYTE, 10> id3{};
        if (!input.read(reinterpret_cast<char*>(id3.data()), id3.size()) || !blockAlign) {
            return;
        }

        // 曲名などの ID3 タグが先頭にある場合はその長さだけ進み、最初の音声フレームを探す。
        std::streamoff frameOffset = 0;
        if (std::memcmp(id3.data(), "ID3", 3) == 0) {
            for (size_t i = 6; i < id3.size(); ++i) {
                frameOffset = (frameOffset << 7) | (id3[i] & 0x7f);
            }
            frameOffset += id3.size();
            if (id3[3] == 4 && (id3[5] & 0x10)) {
                frameOffset += 10; // ID3v2.4の任意フッター
            }
        }
        input.seekg(frameOffset);
        std::array<BYTE, 192> header{};
        if (!input.read(reinterpret_cast<char*>(header.data()), header.size()) || header[0] != 0xff ||
            (header[1] & 0xe6) != 0xe2) {
            return;
        }
        const bool mpeg1 = (header[1] & 0x18) == 0x18;
        const bool mono = (header[3] & 0xc0) == 0xc0;
        const size_t sideInfo = mpeg1 ? (mono ? 17 : 32) : (mono ? 9 : 17);
        const BYTE* xing = header.data() + 4 + sideInfo;
        if ((std::memcmp(xing, "Info", 4) && std::memcmp(xing, "Xing", 4)) || !(xing[7] & 1)) {
            return;
        }
        const uint32_t frameCount =
            (uint32_t{xing[8]} << 24) | (uint32_t{xing[9]} << 16) | (uint32_t{xing[10]} << 8) | xing[11];
        // 可変長のXingフィールド（ファイル長・シーク表・品質）の次がLAMEタグ。
        const BYTE* lame =
            xing + 12 + ((xing[7] & 2) ? 4 : 0) + ((xing[7] & 4) ? 100 : 0) + ((xing[7] & 8) ? 4 : 0);
        if (std::memcmp(lame, "LAME", 4) != 0) {
            return;
        }
        // 隣り合う3バイトに、先頭の遅延と末尾の余白が12ビットずつ詰まっている。長さの単位はどちらもサンプル数。
        const size_t delay = (lame[21] << 4) | (lame[22] >> 4);
        const size_t padding = ((lame[22] & 0x0f) << 8) | lame[23];
        const size_t samplesPerFrame = mpeg1 ? 1152 : 576;
        const uint64_t encoded = uint64_t{frameCount} * samplesPerFrame;
        constexpr size_t decoderDelay = 529;
        const size_t decoded = pcm.size() / blockAlign;

        // Windowsのデコーダーがタグの1フレームを含め、既に528サンプルを省いた場合に限る。
        if (encoded + samplesPerFrame != decoded + decoderDelay - 1 || encoded <= delay + padding ||
            padding < decoderDelay) {
            return;
        }
        const size_t begin = samplesPerFrame + delay + 1;
        const size_t length = static_cast<size_t>(encoded - delay - padding);
        pcm.resize((begin + length) * blockAlign);
        pcm.erase(pcm.begin(), pcm.begin() + begin * blockAlign);
    }

    // 音声は起動時にPCMへ展開し、戦闘中はファイルを開かずに再生する。
    bool ReadPcmSamples(IMFSourceReader* reader, std::vector<BYTE>& pcm) {
        DWORD flags = 0;
        do {
            Microsoft::WRL::ComPtr<IMFSample> sample;
            if (FAILED(reader->ReadSample(MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, nullptr,
                                          sample.GetAddressOf())) ||
                (flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))) {
                return false;
            }
            if (!sample) {
                continue;
            }
            Microsoft::WRL::ComPtr<IMFMediaBuffer> buffer;
            if (FAILED(sample->ConvertToContiguousBuffer(buffer.GetAddressOf()))) {
                return false;
            }
            BYTE* data = nullptr;
            DWORD length = 0;
            if (FAILED(buffer->Lock(&data, nullptr, &length))) {
                return false;
            }
            // 読み出した音声は複数の塊に分かれて届く。一つの再生バッファに収まるか確かめてから末尾に足す。
            const bool fits = length <= XAUDIO2_MAX_BUFFER_BYTES - pcm.size();
            if (fits && length > 0) {
                pcm.insert(pcm.end(), data, data + length);
            }
            buffer->Unlock();
            if (!fits) {
                return false;
            }
        } while (!(flags & MF_SOURCE_READERF_ENDOFSTREAM));
        return !pcm.empty();
    }

    struct GameAudio {
        enum Cue {
            Menu,
            Shot,
            Impact,
            Defeat,
            Experience,
            StartClick,
            StartShot,
            BossWarning,
            BossAttack,
            PlayerHit,
            StageVictory,
            TitleHover,
            TitleArm,
            TitleSalvo,
            AutoCannon,
            ArmorImpact,
            EnemyBreak,
            Cannon,
            Missile,
            Explosion,
            FieldMusic,
            BossMusic,
            Forest,
            Count
        };

        struct Clip {
            /// 終了時に全ボイスを破棄するまで保持するPCM。
            std::vector<BYTE> samples;
            /// 連射で音の末尾を切らずに重ねるための再生先。起動時にのみ確保。
            std::vector<IXAudio2SourceVoice*> voices;
            /// 同時着弾やまとめ取りの音量が跳ね上がらないよう、次に鳴らせる実時間（ミリ秒）を記録。
            ULONGLONG nextPlay = 0;
            /// 入力のチャンネル数。ステレオ出力への定位設定で使用する。
            UINT32 channels = 0;
            /// ループ中のフェード音量（0で停止）。
            float level = 0;
        };

        std::array<Clip, Count> clips{};
        Microsoft::WRL::ComPtr<IXAudio2> engine;
        IXAudio2MasteringVoice* master = nullptr;
        /// ステレオ以外の出力ではXAudio2の標準ミックスを使う。
        bool stereo = false;

        /// 効果音の音程専用。敵や報酬の抽選には使わない。
        uint32_t pitchState = 1993;
        bool ownsCom = false;

        void ApplyVolume() {
            const float level = static_cast<float>(options.volume) / 100;
            if (master) {
                master->SetVolume(level * level);
            }
        }

        bool Available(Cue cue) const {
            return !clips[cue].voices.empty();
        }

        bool LoadCue(Cue cue, const wchar_t* path, int voiceCount) {
            using Microsoft::WRL::ComPtr;
            ComPtr<IMFSourceReader> reader;
            ComPtr<IMFMediaType> request;
            ComPtr<IMFMediaType> output;
            constexpr DWORD stream = MF_SOURCE_READER_FIRST_AUDIO_STREAM;
            if (FAILED(MFCreateSourceReaderFromURL(path, nullptr, reader.GetAddressOf())) ||
                FAILED(MFCreateMediaType(request.GetAddressOf())) ||
                FAILED(request->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) ||
                FAILED(request->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM)) ||
                FAILED(reader->SetCurrentMediaType(stream, nullptr, request.Get())) ||
                FAILED(reader->GetCurrentMediaType(stream, output.GetAddressOf()))) {
                return false;
            }

            std::vector<BYTE> pcm;
            if (!ReadPcmSamples(reader.Get(), pcm)) {
                return false;
            }
            // 実際に得られた PCM の形式を XAudio2 に渡す。音声ごとに違うサンプル周波数やチャンネル数がここで反映される。
            WAVEFORMATEX* format = nullptr;
            UINT32 formatSize = 0;
            if (FAILED(MFCreateWaveFormatExFromMFMediaType(output.Get(), &format, &formatSize))) {
                return false;
            }
            if (std::filesystem::path(path).extension() == L".mp3") {
                TrimMp3Padding(path, format->nBlockAlign, pcm);
            } else if (cue >= Cannon && format->wBitsPerSample == 16 &&
                       format->nBlockAlign == 2 * format->nChannels) {
                // 新しいWAVだけを整える。既存素材のアタックと余韻はそのまま残す。
                auto use = AudioMix::WaveUse::Effect;
                if (cue == FieldMusic) {
                    use = AudioMix::WaveUse::FieldMusic;
                } else if (cue == BossMusic) {
                    use = AudioMix::WaveUse::BossMusic;
                } else if (cue == Forest) {
                    use = AudioMix::WaveUse::Forest;
                }
                AudioMix::PrepareWave(pcm, format->nChannels, format->nSamplesPerSec, use);
            }
            auto& clip = clips[cue];
            clip.channels = format->nChannels;
            if (!pcm.empty()) {
                for (int i = 0; i < voiceCount; ++i) {
                    IXAudio2SourceVoice* voice = nullptr;
                    if (FAILED(engine->CreateSourceVoice(&voice, format))) {
                        break;
                    }
                    clip.voices.push_back(voice);
                }
            }
            CoTaskMemFree(format);
            if (!Available(cue)) {
                return false;
            }
            clip.samples.swap(pcm);
            return true;
        }

        void Init() {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            ownsCom = SUCCEEDED(com);
            if (!ownsCom && com != RPC_E_CHANGED_MODE) {
                return;
            }
            if (FAILED(XAudio2Create(engine.GetAddressOf())) ||
                FAILED(engine->CreateMasteringVoice(&master))) {
                return;
            }
            XAUDIO2_VOICE_DETAILS info{};
            master->GetVoiceDetails(&info);
            stereo = info.InputChannels == 2;
            if (FAILED(MFStartup(MF_VERSION))) {
                return;
            }

            // 同じ音を重ねられる数は、連射間隔や余韻の長さに合わせる。
            struct Source {
                const wchar_t* path;
                int voices;
            };

            constexpr Source sources[] = {
                {L"assets/audio/menu.mp3", 2},
                {L"assets/audio/shot.mp3", 4},
                {L"assets/audio/impact.mp3", 3},
                {L"assets/audio/defeat.mp3", 3},
                {L"assets/audio/experience.mp3", 3},
                {L"assets/audio/start_click.mp3", 2},
                {L"assets/audio/start_shot.mp3", 4},
                {L"assets/audio/boss_warning.wav", 1},
                {L"assets/audio/boss_attack.wav", 2},
                {L"assets/audio/player_hit.wav", 3},
                {L"assets/audio/stage_victory.wav", 1},
                {L"assets/audio/title_hover.wav", 1},
                // 装填から両砲の発射まで0.20秒、発射から暗転完了まで0.60秒。
                {L"assets/audio/title_arm.wav", 1},
                {L"assets/audio/title_salvo.wav", 1},
                {L"assets/audio/auto_cannon.wav", 5},
                {L"assets/audio/armor_impact.wav", 3},
                {L"assets/audio/enemy_break.wav", 4},
                // Soundの元のWAV。こちらだけ読み込み時に無音とループ位置を調整する。
                {L"assets/audio/music-0.6s-d092d13743e6.wav", 6}, // 機関砲
                {L"assets/audio/music-1.1s-df2d1ee3eba3.wav", 2}, // ミサイル発射
                {L"assets/audio/music-1.8s-40485a288519.wav", 3}, // 爆発
                {L"assets/audio/music-34s-f5fb33c0d1aa.wav", 1}, // 通常戦
                {L"assets/audio/music-30s-d0c1742bf0a7.wav", 1}, // ボス戦
                {L"assets/audio/music-18s-7b36d21127b9.wav", 1}, // 森の風と鳥
            };
            static_assert(std::size(sources) == Count);
            for (size_t i = 0; i < Count; ++i) {
                const auto& source = sources[i];
                if (i >= Cannon && GetFileAttributesW(source.path) == INVALID_FILE_ATTRIBUTES) {
                    continue;
                }
                if (!LoadCue(static_cast<Cue>(i), source.path, source.voices)) {
                    OutputDebugStringW(L"Could not load audio: ");
                    OutputDebugStringW(source.path);
                    OutputDebugStringW(L"\n");
                }
            }
            MFShutdown();
            ApplyVolume();
        }

        void Play(Cue cue, float gain = 1, float pitch = 1, float variation = 0, unsigned spacingMs = 0,
                  float pan = 0) {
            auto& clip = clips[cue];
            const auto now = GetTickCount64();
            // 同じ素材を別の演出に使う場合でも、被弾など間隔指定のない通知は止めない。
            if (options.volume == 0 || (spacingMs && now < clip.nextPlay)) {
                return;
            }
            for (auto* voice : clip.voices) {
                XAUDIO2_VOICE_STATE state{};
                voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
                if (state.BuffersQueued) {
                    continue;
                }
                if (variation > 0) {
                    pitchState = pitchState * 1664525u + 1013904223u;
                    pitch += variation * (2.0f * static_cast<float>(pitchState >> 16) / 65535.0f - 1.0f);
                }
                voice->SetFrequencyRatio(pitch);
                voice->SetVolume(gain);
                // ボイスを再利用するので、中央の操作音を含め毎回左右の比率を設定し直す。
                if (stereo) {
                    const float left = std::sqrt(1.0f - pan);
                    const float right = std::sqrt(1.0f + pan);
                    if (clip.channels == 1) {
                        const float matrix[] = {left * 0.7071f, right * 0.7071f};
                        voice->SetOutputMatrix(master, 1, 2, matrix);
                    } else if (clip.channels == 2) {
                        const float matrix[] = {left, 0, 0, right};
                        voice->SetOutputMatrix(master, 2, 2, matrix);
                    }
                }
                XAUDIO2_BUFFER buffer{};
                buffer.pAudioData = clip.samples.data();
                buffer.AudioBytes = static_cast<UINT32>(clip.samples.size());
                buffer.Flags = XAUDIO2_END_OF_STREAM;
                if (SUCCEEDED(voice->SubmitSourceBuffer(&buffer))) {
                    voice->Start();
                    if (spacingMs) {
                        clip.nextPlay = now + spacingMs;
                    }
                }
                return;
            }
        }

        void FadeLoop(Cue cue, float target, float seconds) {
            auto& clip = clips[cue];
            if (!Available(cue) || clip.level == target) {
                return;
            }
            auto* voice = clip.voices.front();
            const float next = AudioMix::Fade(clip.level, target, seconds);
            if (next == clip.level) {
                return;
            }
            // 風の録音は曲より約30dB小さいので、フェードの所要時間を保ったまま約18dB補う。
            voice->SetVolume(next * (cue == Forest ? 8.0f : 1.0f));
            if (clip.level == 0) {
                XAUDIO2_VOICE_STATE state{};
                voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
                if (!state.BuffersQueued) {
                    XAUDIO2_BUFFER buffer{};
                    buffer.pAudioData = clip.samples.data();
                    buffer.AudioBytes = static_cast<UINT32>(clip.samples.size());
                    buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
                    if (FAILED(voice->SubmitSourceBuffer(&buffer))) {
                        return;
                    }
                }
                // ボスを倒したら通常曲の続きから戻す。停止中のバッファを重複登録しない。
                if (FAILED(voice->Start())) {
                    return;
                }
            } else if (next == 0) {
                voice->Stop();
            }
            clip.level = next;
        }

        void Shutdown() {
            for (auto& clip : clips) {
                for (auto* voice : clip.voices) {
                    voice->DestroyVoice();
                }
                clip = {};
            }
            if (master) {
                master->DestroyVoice();
            }
            master = nullptr;
            engine.Reset();
            if (ownsCom) {
                CoUninitialize();
            }
            ownsCom = false;
        }
    } audio;

    namespace Label {
        constexpr auto Sound = u8"サウンド";
        constexpr auto Volume = u8"全体音量";
        constexpr auto Music = u8"BGM音量";
        constexpr auto TestSound = u8"音を確認";
        constexpr auto NoSound = u8"音声出力を利用できません";
        constexpr auto Graphics = u8"グラフィック";
        constexpr auto Fullscreen = u8"フルスクリーン (F11)";
        constexpr auto VSync = u8"垂直同期";
        constexpr auto Antialiasing = u8"アンチエイリアス (4x MSAA)";
        constexpr auto ApplyOnRestart = u8"次回起動時に反映";
        constexpr auto UnsupportedMsaa = u8"この GPU は 4x MSAA 非対応です";
        constexpr auto FrameLimit = u8"最大フレームレート";
        constexpr auto SaveFailed = u8"設定を保存できませんでした。";
    } // namespace Label

    const char* Text(const char8_t* text) {
        return reinterpret_cast<const char*>(text);
    }
} // namespace

void GameSettings::Load() {
    options = Options{};
    file = SettingsPath();
    if (!file.empty()) {
        ReadSettings();
    }
    audio.Init();
}

void GameSettings::Shutdown() {
    SaveSettings();
    audio.Shutdown();
}

void GameSettings::PlayMenuSound() {
    audio.Play(GameAudio::Menu);
}

void GameSettings::PlayTitleHoverSound() {
    // 決定音とは別の音を使い、カーソルを合わせた直後にクリックしても決定音を再生できるようにする。
    audio.Play(GameAudio::TitleHover);
}

void GameSettings::UpdateAudio(AudioMix::Scene scene, bool paused, bool fortress, float seconds) {
    const auto target = AudioMix::Target(scene, paused, fortress, audio.Available(GameAudio::BossMusic));
    const float music = options.music / 100.0f;
    audio.FadeLoop(GameAudio::FieldMusic, target.field * music, seconds);
    audio.FadeLoop(GameAudio::BossMusic, target.boss * music, seconds);
    audio.FadeLoop(GameAudio::Forest, target.forest, seconds);
}

void GameSettings::PlayShotSound() {
    if (audio.Available(GameAudio::AutoCannon)) {
        audio.Play(GameAudio::AutoCannon, 0.40f, 1.0f, 0.055f, 25);
    } else if (audio.Available(GameAudio::Cannon)) {
        audio.Play(GameAudio::Cannon, 0.83f, 1.0f, 0.04f, 25);
    } else {
        // 低めの発砲に短い金属の作動音を重ねる。命中音とは高さを離す。
        audio.Play(GameAudio::Shot, 0.85f, 0.81f, 0.035f, 25);
        audio.Play(GameAudio::Impact, 0.34f, 0.68f, 0.04f);
    }
}

void GameSettings::PlayImpactSound(float pan) {
    if (audio.Available(GameAudio::ArmorImpact)) {
        audio.Play(GameAudio::ArmorImpact, 0.58f, 1.0f, 0.08f, 30, pan);
    } else {
        audio.Play(GameAudio::Impact, 0.92f, 1.16f, 0.08f, 20, pan);
    }
}

void GameSettings::PlayPlayerHitSound() {
    audio.Play(GameAudio::PlayerHit, 0.85f, 0.93f, 0.04f);
}

void GameSettings::PlayDefeatSound(float pan) {
    if (audio.Available(GameAudio::EnemyBreak)) {
        audio.Play(GameAudio::EnemyBreak, 0.58f, 1.0f, 0.08f, 65, pan);
    } else {
        audio.Play(GameAudio::Defeat, 0.88f, 0.94f, 0.08f, 55, pan);
    }
}

void GameSettings::PlayExperienceSound() {
    audio.Play(GameAudio::Experience, 0.72f, 1.12f, 0.13f, 45);
}

void GameSettings::PlayMissileLaunchSound() {
    if (audio.Available(GameAudio::Missile)) {
        // 噴射音が立ち上がる前に、発射入力と同期したロック解除音を入れる。
        audio.Play(GameAudio::StartClick, 0.58f, 0.73f);
        audio.Play(GameAudio::Missile, 1.85f);
    } else {
        audio.Play(GameAudio::StartClick, 0.85f, 0.70f);
        audio.Play(GameAudio::BossAttack, 0.38f, 1.45f);
    }
}

void GameSettings::PlayExplosionSound(float distance, float pan) {
    const float gain = AudioMix::ExplosionGain(distance);
    if (audio.Available(GameAudio::Explosion)) {
        audio.Play(GameAudio::Explosion, gain * 1.09f, 1, 0.05f, 85, pan);
    } else {
        audio.Play(GameAudio::StartShot, gain * 0.84f, 0.69f, 0.05f, 85, pan);
        audio.Play(GameAudio::PlayerHit, gain * 0.30f, 0.58f, 0.03f, 85, pan);
    }
}

void GameSettings::PlayJumpSound() {
    audio.Play(GameAudio::StartClick, 0.6f, 0.76f);
    audio.Play(GameAudio::Shot, 0.38f, 0.56f);
}

void GameSettings::PlayLandingSound() {
    audio.Play(GameAudio::StartShot, 0.39f, 0.54f);
    audio.Play(GameAudio::Impact, 0.8f, 0.72f);
}

void GameSettings::PlayLevelUpSound() {
    audio.Play(GameAudio::Menu, 1.0f, 1.38f);
    audio.Play(GameAudio::Defeat, 0.65f, 1.42f);
}

void GameSettings::PlayUpgradeSound() {
    audio.Play(GameAudio::StartClick, 0.9f, 0.82f);
    audio.Play(GameAudio::Experience, 1.0f, 1.55f);
}

void GameSettings::PlayBossRevealSound() {
    audio.Play(GameAudio::BossAttack, 0.62f, 0.56f);
    audio.Play(GameAudio::StartShot, 0.48f, 0.77f);
}

void GameSettings::PlayBossWarningSound() {
    audio.Play(GameAudio::BossWarning);
}

void GameSettings::PlayBossAttackSound() {
    audio.Play(GameAudio::BossAttack, 0.76f, 1, 0.03f);
}

void GameSettings::PlayGameOverSound() {
    audio.Play(GameAudio::StartShot, 0.72f, 0.52f);
    audio.Play(GameAudio::Defeat, 0.68f, 0.55f);
}

void GameSettings::PlayStageVictorySound() {
    audio.Play(GameAudio::StageVictory, 0.57f);
}

void GameSettings::PlayStartSound() {
    audio.Play(audio.Available(GameAudio::TitleArm) ? GameAudio::TitleArm : GameAudio::StartClick, 0.72f);
}

void GameSettings::PlayStartShotSound() {
    // タイトルの両砲は戦闘中の連射や着弾とは別の再生先を使う。
    if (audio.Available(GameAudio::TitleSalvo)) {
        audio.Play(GameAudio::TitleSalvo, 0.84f);
    } else {
        PlayShotSound();
        PlayExplosionSound(0, 0);
    }
}

bool GameSettings::VSync() {
    return options.vsync;
}

bool GameSettings::Msaa4x() {
    return options.msaa4x;
}

int GameSettings::FrameLimit() {
    return options.frameLimit;
}

bool GameSettings::Fullscreen() {
    return options.fullscreen;
}

void GameSettings::SetFullscreen(bool enabled) {
    if (options.fullscreen == enabled) {
        return;
    }
    options.fullscreen = enabled;
    Application::ApplyDisplayMode(enabled);
    dirty = true;
    SaveSettings();
}

void GameSettings::AddSettingsGlyphs(ImFontGlyphRangesBuilder& glyphs) {
    for (const auto* label :
         {Label::Sound, Label::Volume, Label::Music, Label::TestSound, Label::NoSound, Label::Graphics,
          Label::Fullscreen, Label::VSync, Label::Antialiasing, Label::ApplyOnRestart, Label::UnsupportedMsaa,
          Label::FrameLimit, Label::SaveFailed}) {
        glyphs.AddText(Text(label));
    }

    // タイトルの設定パネルで、本文の外側に表示する見出しとメニュー。
    glyphs.AddText(Text(u8"設定 戻る"));
#ifdef _DEBUG
    glyphs.AddText(Text(u8"シーン移動 タイトル ステージ1 ゲームオーバー ゲームクリア"));
#endif
}

void GameSettings::DrawControls() {
    ImGui::SeparatorText(Text(Label::Sound));
    ImGui::TextUnformatted(Text(Label::Volume));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderInt("##volume", &options.volume, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp)) {
        audio.ApplyVolume();
        dirty = true;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        SaveSettings();
        PlayMenuSound();
    }
    const bool hasMusic = audio.Available(GameAudio::FieldMusic) || audio.Available(GameAudio::BossMusic);
    ImGui::BeginDisabled(!hasMusic);
    ImGui::TextUnformatted(Text(Label::Music));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderInt("##music", &options.music, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp)) {
        dirty = true;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        SaveSettings();
    }
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!audio.Available(GameAudio::Menu));
    if (GameMenuButton::Draw(Text(Label::TestSound))) {
        PlayMenuSound();
    }
    ImGui::EndDisabled();
    if (!audio.Available(GameAudio::Menu)) {
        ImGui::TextDisabled("%s", Text(Label::NoSound));
    }

    ImGui::Spacing();
    ImGui::SeparatorText(Text(Label::Graphics));
    bool full = options.fullscreen;
    if (ImGui::Checkbox(Text(Label::Fullscreen), &full)) {
        SetFullscreen(full);
    }
    if (ImGui::Checkbox(Text(Label::VSync), &options.vsync)) {
        dirty = true;
        SaveSettings();
    }
    const bool supported = Renderer::SupportsMsaa4x();
    bool msaa = supported && options.msaa4x;
    ImGui::BeginDisabled(!supported);
    if (ImGui::Checkbox(Text(Label::Antialiasing), &msaa)) {
        options.msaa4x = msaa;
        dirty = true;
        SaveSettings();
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("%s", Text(supported ? Label::ApplyOnRestart : Label::UnsupportedMsaa));
    ImGui::TextUnformatted(Text(Label::FrameLimit));
    constexpr int limits[] = {30, 60, 120};
    const char* labels[] = {"30 FPS", "60 FPS", "120 FPS"};
    int index = options.frameLimit == 30 ? 0 : options.frameLimit == 120 ? 2 : 1;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::Combo("##fps", &index, labels, IM_ARRAYSIZE(labels))) {
        options.frameLimit = limits[index];
        dirty = true;
        SaveSettings();
    }
    if (saveError) {
        ImGui::TextWrapped("%s", Text(Label::SaveFailed));
    }
}

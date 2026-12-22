#pragma once

#include <objbase.h>
#include <xaudio2.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>
#include "NativeStageAudioSource.hpp"

namespace GakuStage {
class RoarAudio {
    Microsoft::WRL::ComPtr<IXAudio2> engine;
    IXAudio2MasteringVoice* master = nullptr;
    IXAudio2SourceVoice* voice = nullptr;
    std::vector<uint8_t> pcm;
    WAVEFORMATEX format{};
    uint64_t firstFrame = 0;
    float gain = 1.f;
    bool running = false;
    NativeStageAudioSource native;
    double nativeTime = 0;

public:
    ~RoarAudio() { Reset(); }

    // Snapshot the decoded WAV/cache track before the encoder thread starts.
    bool CopyOfflinePcm(std::vector<uint8_t>& data,unsigned& rate) const {
        if(!voice || pcm.empty() || !format.nSamplesPerSec)return false;
        data=pcm;rate=format.nSamplesPerSec;return true;
    }
    bool Native() const { return native.Ready(); }
    bool Ready() const { return voice != nullptr || native.Ready(); }
    bool Running() const { return native.Ready() ? native.Running() : running; }

    int PrepareCut() {return Native()?native.PrepareCut():1;}
    bool CanSchedule(const RoarAudio& old) const {return Native() && old.Native() && native.CanSchedule(old.native);}
    bool ScheduleAfter(RoarAudio& old,double time,double& boundary) {
        return native.ScheduleAfter(old.native,time,boundary);
    }
    double DspClock() const {return native.DspClock();}
    void CancelScheduled(){native.CancelScheduled();}
    void InheritBundle(RoarAudio& old) { native.InheritBundle(old.native); }

    void Swap(RoarAudio& other) noexcept {
        std::swap(native, other.native);
        std::swap(nativeTime, other.nativeTime);
        engine.Swap(other.engine);
        std::swap(master, other.master);
        std::swap(voice, other.voice);
        pcm.swap(other.pcm);
        std::swap(format, other.format);
        std::swap(firstFrame, other.firstFrame);
        std::swap(gain, other.gain);
        std::swap(running, other.running);
    }

    void Reset() {
        native.Reset();
        nativeTime = 0;
        if (voice) voice->DestroyVoice();
        if (master) master->DestroyVoice();
        voice = nullptr;
        master = nullptr;
        engine.Reset();
        pcm.clear();
        format = {};
        gain = 1.f;
        running = false;
    }

    bool Open(const std::filesystem::path& path) {
        std::ifstream file(path, std::ios::binary);
        return Open(file);
    }

    bool Open(std::istream& file) {
        Reset();
        std::array<char, 12> signature{};
        if (!file.read(signature.data(), signature.size()) ||
            std::memcmp(signature.data(), "RIFF", 4) || std::memcmp(signature.data() + 8, "WAVE", 4)) return false;
        while (file) {
            char kind[4];
            uint32_t size = 0;
            if (!file.read(kind, sizeof(kind)) || !file.read(reinterpret_cast<char*>(&size), sizeof(size))) break;
            if (size > 128u * 1024 * 1024) return false;
            const auto next = file.tellg() + std::streamoff(size + (size & 1));
            if (!std::memcmp(kind, "fmt ", 4)) {
                if (size < 16 || !file.read(reinterpret_cast<char*>(&format), 16)) return false;
            } else if (!std::memcmp(kind, "data", 4)) {
                pcm.resize(size);
                if (!file.read(reinterpret_cast<char*>(pcm.data()), size)) return false;
            }
            file.seekg(next);
        }
        if (format.wFormatTag != WAVE_FORMAT_PCM || format.nChannels != 2 ||
            format.wBitsPerSample != 16 || format.nBlockAlign != 4 ||
            !format.nSamplesPerSec || pcm.empty() || pcm.size() % format.nBlockAlign) {
            Reset();
            return false;
        }
        const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool canOpen = SUCCEEDED(apartment) || apartment == RPC_E_CHANGED_MODE;
        const bool opened = canOpen && SUCCEEDED(XAudio2Create(engine.GetAddressOf())) &&
                            SUCCEEDED(engine->CreateMasteringVoice(&master));
        if (SUCCEEDED(apartment)) CoUninitialize();
        if (!opened) {
            Reset();
            return false;
        }
        if (Seek(0)) return true;
        Reset();
        return false;
    }

    bool OpenNative(UnityIl2CppBridge& il, void* bundle, bool owned, const std::string& resource,
                    double start, double trim, double duration, float gain) {
        Reset();
        if (native.Open(il, bundle, owned, resource, start, trim, duration, gain)) {
            native.Volume(1.f);
            return true;
        }
        native.Reset();
        return false;
    }

    void SetTimelineTime(double seconds) { nativeTime = seconds; }

    bool Seek(double seconds) {
        if (!std::isfinite(seconds)) return false;
        if (native.Ready()) {
            nativeTime = seconds;
            return native.Seek(seconds);
        }
        if (!engine) return false;
        const auto frames = pcm.size() / format.nBlockAlign;
        firstFrame = static_cast<uint64_t>(std::clamp(seconds * format.nSamplesPerSec, 0.0, double(frames)));
        if (voice) voice->DestroyVoice();
        voice = nullptr;
        if (FAILED(engine->CreateSourceVoice(&voice, &format))) return false;
        voice->SetVolume(gain);
        if (firstFrame < frames) {
            XAUDIO2_BUFFER buffer{};
            buffer.Flags = XAUDIO2_END_OF_STREAM;
            buffer.AudioBytes = static_cast<UINT32>(pcm.size());
            buffer.pAudioData = pcm.data();
            buffer.PlayBegin = static_cast<UINT32>(firstFrame);
            if (FAILED(voice->SubmitSourceBuffer(&buffer))) return false;
        }
        return !running || SUCCEEDED(voice->Start());
    }

    bool Playing(bool play) {
        if (native.Ready()) return native.Playing(play, nativeTime);
        if (!voice) return false;
        if (running == play) return true;
        if (FAILED(play ? voice->Start() : voice->Stop())) return false;
        running = play;
        return true;
    }

    double Position() const {
        if (native.Ready()) return native.Position();
        XAUDIO2_VOICE_STATE state{};
        voice->GetState(&state);
        return double(firstFrame + state.SamplesPlayed) / format.nSamplesPerSec;
    }

    bool HasBuffer() const {
        if (native.Ready()) return false;
        XAUDIO2_VOICE_STATE state{};
        voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        return state.BuffersQueued != 0;
    }

    void Volume(float value) {
        if (native.Ready()) {
            if (gain != value) native.Volume(value);
            gain = value;
            return;
        }
        if (!voice || gain == value) return;
        gain = value;
        voice->SetVolume(gain);
    }
};
}

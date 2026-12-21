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
    UINT32 loopStart = 0;
    bool repeatMusic = true;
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
        std::swap(loopStart, other.loopStart);
        std::swap(repeatMusic, other.repeatMusic);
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
        loopStart = 0;
        repeatMusic = true;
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

    bool OpenExam(std::filesystem::path file) {
        unsigned frame = 0;
        auto marker = file;
        if (!(std::ifstream(marker.replace_extension(".loop")) >> frame) || !frame || !Open(file)) return false;
        loopStart = frame;
        if (format.nSamplesPerSec == 48000 && frame < pcm.size()/4 && Seek(0)) return true;
        Reset();
        return false;
    }

    bool ExamMusic() const { return loopStart != 0; }
    double ExamDuration() const {
        return voice && loopStart && format.nBlockAlign && format.nSamplesPerSec
            ? double(pcm.size()/format.nBlockAlign)/format.nSamplesPerSec : 0.0;
    }
    static uint64_t ExamFrame(uint64_t frame,uint64_t frames,uint64_t loop) {
        return loop && loop<frames && frame>=frames ? loop+(frame-loop)%(frames-loop) : frame;
    }
    double ExamPosition(bool repeat) const {
        if (!ExamDuration()) return 0;
        XAUDIO2_VOICE_STATE state{};
        voice->GetState(&state);
        // XAudio2 resets SamplesPlayed after XAUDIO2_END_OF_STREAM.
        if (!repeat && !state.BuffersQueued) return ExamDuration();
        const uint64_t frames=pcm.size()/format.nBlockAlign;
        const auto played=firstFrame+state.SamplesPlayed;
        return double(repeat ? ExamFrame(played,frames,loopStart) :
            std::min<uint64_t>(played,frames))/format.nSamplesPerSec;
    }

    bool ExamRepeating() const { return repeatMusic; }
    bool Seek(double seconds, bool repeat = true) {
        if (!std::isfinite(seconds)) return false;
        if (native.Ready()) {
            nativeTime = seconds;
            return native.Seek(seconds);
        }
        if (!engine) return false;
        const auto frames = pcm.size() / format.nBlockAlign;
        firstFrame = static_cast<uint64_t>(std::clamp(seconds * format.nSamplesPerSec, 0.0, double(frames)));
        if (loopStart && firstFrame >= frames)
            firstFrame = loopStart + (static_cast<uint64_t>(seconds*format.nSamplesPerSec)-loopStart) % (frames-loopStart);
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
            repeatMusic = repeat;
            if (loopStart && repeatMusic) {
                // Play the requested remainder once, then repeat the ACB's second block.
                buffer.Flags = 0;
                if (FAILED(voice->SubmitSourceBuffer(&buffer))) return false;
                buffer.PlayBegin = buffer.LoopBegin = loopStart;
                buffer.PlayLength = buffer.LoopLength = static_cast<UINT32>(frames-loopStart);
                buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
            }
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

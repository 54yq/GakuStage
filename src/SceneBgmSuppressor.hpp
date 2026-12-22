#pragma once

#include <windows.h>
#include <cmath>
#include <optional>
#include <string>

namespace GakuStage {

class SceneBgmSuppressor {
public:
    bool TakenOverFromOther() const { return takenOverFromOther_; }
    bool Active() const { return requested_; }

    void Tick(UnityIl2CppBridge& il, bool enabled, const GakuLogService* log, bool examOutput=false) {
        if (!enabled) {
            if (requested_) Release(il, log, true);
            return;
        }

        EnsureBindings(il);

        const float unity = UnityVolume(il);
        const float cri = CriVolume();

        // Detect if another plugin (e.g. GakuMotion) already muted the scene BGM before us.
        if (!requested_) {
            const bool unityAlreadyMuted = std::isfinite(unity) && unity == 0.0f && !unityOriginal_;
            const bool criAlreadyMuted = std::isfinite(cri) && cri == 0.0f && !criOriginal_;
            takenOverFromOther_ = unityAlreadyMuted || criAlreadyMuted;
        }

        if (setUnityVolume_ && std::isfinite(unity) && unity > 0.0f) {
            unityOriginal_ = unity;
            SetUnityVolume(il, 0.0f);
        }
        if (examOutput) {
            // CampusSoundPlayer needs MasterOut. Keep Unity muted and leave
            // externally muted buses alone. Scene() pauses the game BGM.
            if (setCriVolume_ && criOriginal_ && cri >= 0.f) {
                if (cri == 0.f || cri == *criOriginal_) setCriVolume_("MasterOut", *criOriginal_);
                criOriginal_.reset();
            }
        } else if (setCriVolume_ && std::isfinite(cri) && cri > 0.0f) {
            criOriginal_ = cri;
            setCriVolume_("MasterOut", 0.0f);
        }

        if ((!requested_ || examOutput_ != examOutput) && log && log->write) {
            const auto msg = std::string("[GakuStage][SceneBgm] enabled=1 takenOver=") +
                (takenOverFromOther_ ? "1" : "0") +
                " examOutput=" + (examOutput ? "1" : "0") + " Unity=" + std::to_string(unity) + "->" + std::to_string(UnityVolume(il)) +
                " CRI=" + std::to_string(cri) + "->" + std::to_string(CriVolume());
            log->write(log->context, GAKU_LOG_INFO, msg.c_str());
        }
        examOutput_ = examOutput;
        requested_ = true;
    }

    void Release(UnityIl2CppBridge& il, const GakuLogService* log, bool userDisabled = false) {
        if (il.ready) EnsureBindings(il);

        const float curUnity = il.ready ? UnityVolume(il) : -1.0f;
        if (setUnityVolume_ && il.ready && std::isfinite(curUnity) && curUnity == 0.0f) {
            if (unityOriginal_) {
                SetUnityVolume(il, *unityOriginal_);
            } else if (userDisabled && takenOverFromOther_) {
                SetUnityVolume(il, 1.0f);
            }
        }

        const float curCri = CriVolume();
        if (setCriVolume_ && std::isfinite(curCri) && curCri == 0.0f) {
            if (criOriginal_) {
                setCriVolume_("MasterOut", *criOriginal_);
            } else if (userDisabled && takenOverFromOther_) {
                setCriVolume_("MasterOut", 1.0f);
            }
        }

        if (requested_ && log && log->write) {
            const auto msg = std::string("[GakuStage][SceneBgm] released Unity=") +
                std::to_string(il.ready ? UnityVolume(il) : -1.0f) +
                " CRI=" + std::to_string(CriVolume());
            log->write(log->context, GAKU_LOG_INFO, msg.c_str());
        }

        unityOriginal_.reset();
        criOriginal_.reset();
        requested_ = false;
        takenOverFromOther_ = false;
    }

private:
    void EnsureBindings(UnityIl2CppBridge& il) {
        if (il.ready && il.classGetMethod && (!getUnityVolume_ || !setUnityVolume_)) {
            if (auto* cls = il.FindClass("UnityEngine", "AudioListener")) {
                getUnityVolume_ = il.classGetMethod(cls, "get_volume", 0);
                setUnityVolume_ = il.classGetMethod(cls, "set_volume", 1);
            }
        }
        HMODULE mod = GetModuleHandleW(L"cri_ware_unity.dll");
        if (mod != criModule_) {
            criOriginal_.reset();
            criModule_ = mod;
            getCriVolume_ = mod ? reinterpret_cast<GetCriVolFn>(GetProcAddress(mod, "criAtomExAsr_GetBusVolumeByName")) : nullptr;
            setCriVolume_ = mod ? reinterpret_cast<SetCriVolFn>(GetProcAddress(mod, "criAtomExAsr_SetBusVolumeByName")) : nullptr;
        }
    }

    float UnityVolume(UnityIl2CppBridge& il) const {
        if (!getUnityVolume_) return -1.0f;
        return il.ReadValue<float>(getUnityVolume_, nullptr, -1.0f);
    }

    void SetUnityVolume(UnityIl2CppBridge& il, float volume) const {
        if (!setUnityVolume_) return;
        void* args[] = { &volume };
        il.Invoke(setUnityVolume_, nullptr, args);
    }

    float CriVolume() const {
        if (!getCriVolume_ || !criModule_ || GetModuleHandleW(L"cri_ware_unity.dll") != criModule_) return -1.0f;
        float volume = -1.0f;
        getCriVolume_("MasterOut", &volume);
        return volume;
    }

    using GetCriVolFn = void (*)(const char*, float*);
    using SetCriVolFn = void (*)(const char*, float);

    void* getUnityVolume_ = nullptr;
    void* setUnityVolume_ = nullptr;
    HMODULE criModule_ = nullptr;
    GetCriVolFn getCriVolume_ = nullptr;
    SetCriVolFn setCriVolume_ = nullptr;
    std::optional<float> unityOriginal_;
    bool examOutput_{};
    std::optional<float> criOriginal_;
    bool requested_ = false;
    bool takenOverFromOther_ = false;
};

}  // namespace GakuStage

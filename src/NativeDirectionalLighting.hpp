#pragma once
#include "StageLightingProbe.hpp"
#include "../include/GkJsonLite.hpp"

namespace GakuStage {

class NativeDirectionalLighting {
    using Quat = std::array<float, 4>;
    struct Cue { double start, end; float pitch, yaw; bool nativeOnly; };
    std::vector<Cue> cues;
    void *light{}, *transform{}, *sun{};
    bool shadowLeased{}, sunLeased{};
    float originalStrength{};
    bool rotationLeased{};
    Quat previousRotation{}, writtenRotation{};
    void *getIntensity{}, *getShadow{}, *setShadow{}, *getMode{};
    void *getSun{}, *setSun{}, *euler{}, *setRotation{}, *getRotation{}, *getWorldRotation{}, *getEnabled{};
    bool lightsEnabled{}, rotationOnly{};
    bool renderCue{}, cueRepairsShadows{};
    double cueTime{};
    Quat cueOrientation{};
    uint64_t lateCorrections{};
    float lateAngle{};
    const char* state{"unavailable"};
    float expected{-1.f}, actual{-1.f}, shadow{-1.f};

public:
    const char* State() const { return state; }
    float Expected() const { return expected; }
    float Actual() const { return actual; }
    float Shadow() const { return shadow; }
    bool Enabled() const { return lightsEnabled; }
    uint64_t LateCorrections() const { return lateCorrections; }
    float LateAngle() const { return lateAngle; }

    StageLightingProbe::Light Observe(UnityIl2CppBridge& il) const {
        StageLightingProbe::Light sample;
        auto* source = light ? il.gcTarget(light) : nullptr;
        auto* anchor = transform ? il.gcTarget(transform) : nullptr;
        if (source) {
            sample.intensity = il.ReadValue<float>(getIntensity, source, NAN);
            sample.enabled = getEnabled && il.ReadBool(getEnabled, source);
        }
        if (anchor) sample.rotation = il.ReadValue<Quat>(getWorldRotation, anchor, sample.rotation);
        return sample;
    }

    static bool SameRotation(const Quat& a, const Quat& b) {
        float dot = 0.f;
        for (size_t i = 0; i < a.size(); ++i) dot += a[i] * b[i];
        return std::isfinite(dot) && std::abs(dot) >= 0.99999f;
    }

    void RestoreRotation(UnityIl2CppBridge& il) {
        auto* anchor = transform ? il.gcTarget(transform) : nullptr;
        if (anchor && rotationLeased && SameRotation(il.ReadValue<Quat>(getRotation, anchor), writtenRotation)) {
            void* args[]{previousRotation.data()};
            il.InvokeSetter(setRotation, anchor, args);
        }
        rotationLeased = false;
    }

    void RestoreShadow(UnityIl2CppBridge& il) {
        auto* source = light ? il.gcTarget(light) : nullptr;
        if (source && shadowLeased && std::abs(il.ReadValue<float>(getShadow, source, NAN)-1.f) < 0.001f) {
            void* args[]{&originalStrength};
            il.InvokeSetter(setShadow, source, args);
        }
        if (sunLeased && source && il.Invoke(getSun, nullptr) == source) {
            void* args[]{sun ? il.gcTarget(sun) : nullptr};
            void* exception = nullptr;
            il.runtimeInvoke(setSun, nullptr, args, &exception);
        }
        if (sun) il.gcFree(sun);
        sun = nullptr;
        shadowLeased = sunLeased = false;
    }

    void SelectSun(UnityIl2CppBridge& il, void* source) {
        if (!getSun || !setSun) return;
        auto* previous = il.Invoke(getSun, nullptr);
        if (previous == source) return;
        auto* previousHandle = previous ? il.gcNew(previous, false) : nullptr;
        if (previous && !previousHandle) return;
        void* args[]{source};
        void* exception = nullptr;
        il.runtimeInvoke(setSun, nullptr, args, &exception);
        if (!exception && il.Invoke(getSun, nullptr) == source) {
            if (sun) il.gcFree(sun);
            sun = previousHandle;
            sunLeased = true;
        } else if (previousHandle) {
            il.gcFree(previousHandle);
        }
    }

    void Reset(UnityIl2CppBridge& il) {
        RestoreShadow(il);
        RestoreRotation(il);
        if (light) il.gcFree(light);
        if (transform) il.gcFree(transform);
        light = transform = nullptr;
        cues.clear();
        state = "unavailable";
        expected = actual = shadow = -1.f;
        lightsEnabled = renderCue = rotationOnly = false;
        lateCorrections = 0;
        lateAngle = 0.f;
    }

    bool Bind(UnityIl2CppBridge& il, void* source, void* owner, const GakuMotion::jsonlite::Value& definition) {
        Reset(il);
        const auto* list = definition.Find("cues");
        rotationOnly = definition.BoolPath("rotationOnly", false);
        auto* lightClass = il.FindClass("UnityEngine", "Light");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* tr = il.FindClass("UnityEngine", "Transform");
        auto* quat = il.FindClass("UnityEngine", "Quaternion");
        auto* settings = il.FindClass("UnityEngine", "RenderSettings");
        if (!source || !owner || !list || !list->IsArray() || !list->Size() || list->Size() > 512 ||
            !lightClass || !go || !tr || !quat) return false;
        getEnabled = il.classGetMethod(lightClass, "get_isActiveAndEnabled", 0);
        getIntensity = il.classGetMethod(lightClass, "get_intensity", 0);
        getShadow = il.classGetMethod(lightClass, "get_shadowStrength", 0);
        setShadow = il.classGetMethod(lightClass, "set_shadowStrength", 1);
        getMode = il.classGetMethod(lightClass, "get_shadows", 0);
        auto* getType = il.classGetMethod(lightClass, "get_type", 0);
        getRotation = il.classGetMethod(tr, "get_localRotation", 0);
        getWorldRotation = il.classGetMethod(tr, "get_rotation", 0);
        setRotation = il.classGetMethod(tr, "set_localRotation", 1);
        euler = il.FindMethodWithParams(quat, "Euler", 1, "Vector3");
        getSun = settings ? il.classGetMethod(settings, "get_sun", 0) : nullptr;
        setSun = settings ? il.classGetMethod(settings, "set_sun", 1) : nullptr;
        auto* getTransform = il.classGetMethod(go, "get_transform", 0);
        auto* anchor = getTransform ? il.Invoke(getTransform, owner) : nullptr;
        if (!anchor || !getType || il.ReadValue<int>(getType, source, -1) != 1 ||
            !getIntensity || !getRotation || !setRotation || !euler) return false;
        for (const auto& row : list->arrayItems) {
            Cue cue{row.FloatPath("start", NAN), row.FloatPath("end", NAN),
                    row.FloatPath("pitch", NAN), row.FloatPath("yaw", NAN), row.BoolPath("nativeOnly", false)};
            if (!std::isfinite(cue.start) || !std::isfinite(cue.end) || cue.start < 0 || cue.end <= cue.start ||
                !std::isfinite(cue.pitch) || !std::isfinite(cue.yaw) ||
                (!cues.empty() && cue.start < cues.back().start)) {
                cues.clear();
                return false;
            }
            cues.push_back(cue);
        }
        light = il.gcNew(source, false);
        transform = il.gcNew(anchor, false);
        if (!light || !transform) {
            Reset(il);
            return false;
        }
        state = "bound";
        return true;
    }

    void VerifyRender(UnityIl2CppBridge& il) {
        if (!light) return;
        auto* source = il.gcTarget(light);
        if (!source) return;
        if (renderCue) {
            auto* anchor = transform ? il.gcTarget(transform) : nullptr;
            const auto rotation = anchor ? il.ReadValue<Quat>(getRotation, anchor, {NAN,NAN,NAN,NAN})
                                         : Quat{NAN,NAN,NAN,NAN};
            if (!SameRotation(rotation, cueOrientation)) {
                float dot = 0.f;
                for (size_t axis = 0; axis < rotation.size(); ++axis) dot += rotation[axis] * cueOrientation[axis];
                if (std::isfinite(dot))
                    lateAngle = std::max(lateAngle, 114.591559f * std::acos(std::clamp(std::abs(dot), 0.f, 1.f)));
                ++lateCorrections;
                Apply(il, cueTime, true, cueRepairsShadows);
            }
        }
        lightsEnabled = getEnabled && il.ReadBool(getEnabled, source);
        actual = il.ReadValue<float>(getIntensity, source, -1.f);
        shadow = getShadow ? il.ReadValue<float>(getShadow, source, -1.f) : -1.f;
        if (!std::isfinite(actual)) actual = -1.f;
        if (!std::isfinite(shadow)) shadow = -1.f;
        if (renderCue && cueRepairsShadows && !rotationOnly && lightsEnabled && actual > 0.001f &&
            shadow > 0.f && getMode && il.ReadValue<int>(getMode, source, 0) != 0) {
            SelectSun(il, source);
        }
        auto* anchor = renderCue && transform ? il.gcTarget(transform) : nullptr;
        const bool orientationMatches = !renderCue || (anchor && SameRotation(
            il.ReadValue<Quat>(getRotation, anchor, {NAN,NAN,NAN,NAN}), cueOrientation));
        if (!orientationMatches) state = "render_value_unconfirmed";
    }

    void Apply(UnityIl2CppBridge& il, double seconds, bool active, bool repairShadows) {
        if (!light || !transform) return;
        auto* source = il.gcTarget(light);
        auto* anchor = il.gcTarget(transform);
        expected = -1.f;
        renderCue = false;
        actual = source ? il.ReadValue<float>(getIntensity, source, -1.f) : -1.f;
        shadow = source && getShadow ? il.ReadValue<float>(getShadow, source, -1.f) : -1.f;
        if (!std::isfinite(actual)) actual = -1.f;
        if (!std::isfinite(shadow)) shadow = -1.f;
        lightsEnabled = source && getEnabled && il.ReadBool(getEnabled, source);
        if (!active || !source || !anchor) {
            RestoreShadow(il);
            RestoreRotation(il);
            state = "inactive";
            return;
        }
        const Cue* selected = nullptr;
        for (const auto& cue : cues) {
            if (seconds < cue.start) break;
            if (seconds >= cue.end) continue;
            if (selected) {
                RestoreRotation(il);
                RestoreShadow(il);
                state = "native_blend";
                return;
            }
            selected = &cue;
        }
        if (!selected || selected->nativeOnly) {
            RestoreRotation(il);
            RestoreShadow(il);
            state = selected ? "native_curve" : "native_gap";
            return;
        }
        // The native lighting sequence owns intensity. The equipment cue may
        // describe a different value from the one the game resolves for rendering.
        expected = actual;
        std::array<float, 3> angles{selected->pitch, selected->yaw, 0.f};
        void* eulerArgs[]{angles.data()};
        const auto wanted = il.ReadValue<Quat>(euler, nullptr, {NAN,NAN,NAN,NAN}, eulerArgs);
        if (std::all_of(wanted.begin(), wanted.end(), [](float value) { return std::isfinite(value); })) {
            renderCue = true;
            cueTime = seconds;
            cueRepairsShadows = repairShadows;
            cueOrientation = wanted;
        }
        const auto rotation = il.ReadValue<Quat>(getRotation, anchor, {NAN,NAN,NAN,NAN});
        bool rotationOk = SameRotation(rotation, wanted);
        if (!rotationOk && std::all_of(wanted.begin(), wanted.end(), [](float value) { return std::isfinite(value); }) &&
            std::all_of(rotation.begin(), rotation.end(), [](float value) { return std::isfinite(value); })) {
            if (!rotationLeased || !SameRotation(rotation, writtenRotation)) previousRotation = rotation;
            writtenRotation = wanted;
            void* args[]{writtenRotation.data()};
            rotationLeased = il.InvokeSetter(setRotation, anchor, args);
            rotationOk = rotationLeased && SameRotation(il.ReadValue<Quat>(getRotation, anchor), wanted);
        }
        state = rotationOk ? "authored_rotation" : "write_unconfirmed";
        if (rotationOnly) {
            return;
        }

        if (!repairShadows || !lightsEnabled || actual <= 0.001f || !getShadow || !setShadow || !getMode ||
            il.ReadValue<int>(getMode, source, 0) == 0) {
            RestoreShadow(il);
            return;
        }
        if (std::isfinite(shadow) && shadow >= 0.f && shadow < 0.001f) {
            const float previous = shadow;
            float strength = 1.f;
            void* args[]{&strength};
            if (il.InvokeSetter(setShadow, source, args)) {
                if (!shadowLeased) originalStrength = previous;
                shadowLeased = true;
                shadow = il.ReadValue<float>(getShadow, source, -1.f);
            }
        }
        if (shadow > 0.f) SelectSun(il, source);
    }
};

}

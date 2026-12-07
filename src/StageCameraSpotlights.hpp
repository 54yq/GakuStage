#pragma once

#include "PhotographyLighting.hpp"
#include <span>

namespace GakuStage {

class StageCameraSpotlights {
    using Vec = std::array<float, 3>;
    using Quat = std::array<float, 4>;
    using Window = std::array<double, 2>;
    struct CueBinding {
        std::wstring_view path;
        std::span<const Window> windows;
    };
    inline static constexpr Window cut45[]{{106.4, 110.3}};
    inline static constexpr Window cut54[]{{120.18333333333334, 120.63333333333334}};
    inline static constexpr Window cut55[]{{128.86666666666667, 130.98333333333332}};
    inline static constexpr Window stageTama[]{{108.36666666666666, 110.3}, {111.4, 112.48333333333332},
        {129.81666666666666, 133.63333333333335}, {140.96666666666667, 146.63333333333333}};
    inline static constexpr CueBinding directLightCues[]{
        {L"RealLight/Stgage/Point Light_Stage_cut-45", cut45},
        {L"RealLight/Stgage/Point Light_Stage_cut-54-00", cut54},
        {L"RealLight/Stgage/Point Light_Stage_cut-54-01", cut54},
        {L"RealLight/Stgage/Point Light_Chara_cut-55", cut55},
        {L"RealLight/Stgage/Point Light_Stage_tama", stageTama}};
    struct Fixture {
        void* component{};
        const CueBinding* cue{};
        Vec originalPosition{}, writtenPosition{};
        Quat originalRotation{}, writtenRotation{};
        bool leased{};
    };
    std::vector<Fixture> fixtures;
    void* virtualHead{};
    void (*readField)(void*, void*, void*){};
    void *activeField{}, *cameraField{}, *anchorField{}, *yawField{}, *pitchField{}, *rollField{},
         *distanceField{}, *offsetField{};
    void *getTransform{}, *getPosition{}, *getRotation{}, *getForward{}, *getParent{}, *setPose{}, *euler{};

    std::wstring Path(UnityIl2CppBridge& il, void* transform) const {
        std::wstring path;
        for (int depth = 0; transform && depth < 16; ++depth) {
            auto* go = il.Invoke(il.mComponentGetGo, transform);
            const auto name = go ? LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, go)) : L"";
            if (name.empty()) return {};
            path = path.empty() ? name : name + L"/" + path;
            transform = il.Invoke(getParent, transform);
        }
        return transform ? std::wstring{} : path;
    }

    void Write(UnityIl2CppBridge& il, void* transform, Vec position, Quat rotation) const {
        void* args[]{position.data(), rotation.data()};
        il.InvokeSetter(setPose, transform, args);
    }

    void Restore(UnityIl2CppBridge& il, Fixture& fixture, void* transform) const {
        if (fixture.leased && transform &&
            il.ReadValue<Vec>(getPosition, transform) == fixture.writtenPosition &&
            il.ReadValue<Quat>(getRotation, transform) == fixture.writtenRotation)
            Write(il, transform, fixture.originalPosition, fixture.originalRotation);
        fixture.leased = false;
    }

public:
    static bool Supports(std::string_view timeline) {
        constexpr std::array timelines{"tln_live_all-007-stage-performance.bundle",
            "tln_live_all-008-stage-performance.bundle", "tln_live_all-017-stage-performance.bundle",
            "tln_live_amao-001-stage-performance.bundle", "tln_live_fktn-002-stage-performance.bundle",
            "tln_live_hmsz-001-stage-performance.bundle", "tln_live_hmsz-002-stage-performance.bundle",
            "tln_live_hume-001-stage-performance.bundle", "tln_live_hume-002-stage-performance.bundle",
            "tln_live_kcna-002-stage-performance.bundle"};
        return std::find(timelines.begin(), timelines.end(), timeline) != timelines.end();
    }
    bool Bound() const { return !fixtures.empty(); }

    void Bind(UnityIl2CppBridge& il, int scene, std::string_view timeline) {
        if (!Supports(timeline)) return;
        auto* klass = il.FindClass("Campus.Common", "CampusTransformAnchor");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* component = il.FindClass("UnityEngine", "Component");
        auto* quaternion = il.FindClass("UnityEngine", "Quaternion");
        auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
        if (!klass || !transform || !component || !quaternion || !assembly) return;
        auto field = reinterpret_cast<void*(*)(void*, const char*)>(
            GetProcAddress(assembly, "il2cpp_class_get_field_from_name"));
        readField = reinterpret_cast<decltype(readField)>(GetProcAddress(assembly, "il2cpp_field_get_value"));
        if (!field || !readField) return;
        activeField = field(klass, "anchorActive");
        cameraField = field(klass, "useCamera");
        anchorField = field(klass, "anchor");
        yawField = field(klass, "yaw");
        pitchField = field(klass, "pitch");
        rollField = field(klass, "roll");
        distanceField = field(klass, "distance");
        offsetField = field(klass, "anchorOffset");
        euler = il.FindMethodWithParams(quaternion, "Euler", 1, "Vector3");
        getTransform = il.classGetMethod(component, "get_transform", 0);
        getPosition = il.classGetMethod(transform, "get_position", 0);
        getRotation = il.classGetMethod(transform, "get_rotation", 0);
        getForward = il.classGetMethod(transform, "get_forward", 0);
        getParent = il.classGetMethod(transform, "get_parent", 0);
        setPose = il.classGetMethod(transform, "SetPositionAndRotation", 2);
        if (!activeField || !cameraField || !anchorField || !yawField || !pitchField || !rollField ||
            !distanceField || !offsetField || !euler || !getTransform || !getPosition ||
            !getRotation || !getForward || !getParent || !setPose) return;
        const bool special = timeline == "tln_live_hmsz-001-stage-performance.bundle";
        PhotographyLighting::VisitSceneComponents(il, transform, scene, [&](void* value, void* go) {
            if (!virtualHead && LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, go)) == L"Head" &&
                Path(il, value) == L"VirtualActor_00/Head")
                virtualHead = il.gcNew(value, false);
        });
        if (!virtualHead) return;
        constexpr std::array cutNames{L"SpotLight_Chara_cut-51", L"SpotLight_Chara_cut-56",
            L"SpotLight_Chara_cut-57", L"SpotLight_Chara_cut-59", L"SpotLight_Chara_cut-61",
            L"SpotLight_Chara_cut-63", L"SpotLight_Chara_cut-68", L"SpotLight_Chara_cut-71_01",
            L"SpotLight_Chara_cut-78"};
        PhotographyLighting::VisitSceneComponents(il, klass, scene, [&](void* value, void*) {
            const auto path = Path(il, il.Invoke(getTransform, value));
            const bool trio = path == L"RealLight/Spot Light_C" || path == L"RealLight/Spot Light_L" ||
                              path == L"RealLight/Spot Light_R";
            const bool additional = timeline == "tln_live_all-007-stage-performance.bundle" &&
                                    path == L"RealLight/RealLight_Actor/Spot Light_a";
            constexpr std::wstring_view cutPrefix = L"RealLight/RealLight_CH/";
            const bool cut = special && path.starts_with(cutPrefix) &&
                std::find(cutNames.begin(), cutNames.end(), std::wstring_view(path).substr(cutPrefix.size())) != cutNames.end();
            if (trio || additional || cut)
                if (auto* handle = il.gcNew(value, false)) fixtures.push_back({handle});
        });
        if (!special) return;
        auto* lightClass = il.FindClass("UnityEngine", "Light");
        auto* getType = lightClass ? il.classGetMethod(lightClass, "get_type", 0) : nullptr;
        if (!getType) return;
        PhotographyLighting::VisitSceneComponents(il, lightClass, scene, [&](void* value, void*) {
            if (il.ReadValue<int>(getType, value, -1) != 0) return;
            const auto path = Path(il, il.Invoke(getTransform, value));
            for (const auto& cue : directLightCues)
                if (path == cue.path)
                    if (auto* handle = il.gcNew(value, false)) fixtures.push_back({handle, &cue});
        });
    }

    void Apply(UnityIl2CppBridge& il, void* camera, void* head = nullptr, double time = -1.) {
        auto* cameraTransform = camera && head && getTransform ? il.Invoke(getTransform, camera) : nullptr;
        const Vec invalid{NAN, NAN, NAN};
        const auto cameraForward = cameraTransform ? il.ReadValue<Vec>(getForward, cameraTransform, invalid) : invalid;
        const auto pivot = cameraTransform ? il.ReadValue<Vec>(getPosition, head, invalid) : invalid;
        const auto cameraYaw = std::atan2(cameraForward[0], cameraForward[2]);
        for (auto& fixture : fixtures) {
            auto* component = fixture.component ? il.gcTarget(fixture.component) : nullptr;
            auto* transform = component ? il.Invoke(getTransform, component) : nullptr;
            if (!transform) continue;
            Restore(il, fixture, transform);
            if (!std::isfinite(cameraYaw) || std::hypot(cameraForward[0], cameraForward[2]) < 0.001f) continue;
            bool bound = false, usesCamera = false;
            float yaw = NAN, pitch = NAN, roll = NAN, distance = NAN;
            Vec offset = invalid;
            if (fixture.cue) {
                if (std::none_of(fixture.cue->windows.begin(), fixture.cue->windows.end(),
                    [time](const Window& win) { return win[0] <= time && time < win[1]; })) continue;
                // These five native clips share a pose; the native mixer still sets color, intensity and fades.
                yaw = 276.36328125f;
                pitch = 33.89744186f;
                roll = 155.30670166f;
                distance = 2.53912926f;
                offset = {1.01450324f, -0.79123592f, -0.66060162f};
            } else {
                readField(component, activeField, &bound);
                readField(component, cameraField, &usesCamera);
                if (!bound || !usesCamera) continue;
                void* anchor = nullptr;
                readField(component, anchorField, &anchor);
                if (!anchor || anchor != il.gcTarget(virtualHead)) continue;
                readField(component, yawField, &yaw);
                readField(component, pitchField, &pitch);
                readField(component, rollField, &roll);
                readField(component, distanceField, &distance);
                readField(component, offsetField, offset.data());
            }
            const auto position = il.ReadValue<Vec>(getPosition, transform, invalid);
            const auto rotation = il.ReadValue<Quat>(getRotation, transform, {NAN, NAN, NAN, NAN});
            const auto finite = [](const auto& values) {
                return std::all_of(values.begin(), values.end(), [](float v) { return std::isfinite(v); });
            };
            Vec angles{pitch, cameraYaw * 57.29577951f + yaw, roll};
            if (!finite(pivot) || !finite(offset) || !finite(position) || !finite(rotation) ||
                !finite(angles) || !std::isfinite(distance) || distance <= 0.f) continue;
            void* args[]{angles.data()};
            const auto aim = il.ReadValue<Quat>(euler, nullptr, {NAN, NAN, NAN, NAN}, args);
            if (!finite(aim)) continue;
            const auto [x,y,z,w] = aim;
            const Vec forward{2.f*(x*z + w*y), 2.f*(y*z - w*x), 1.f - 2.f*(x*x + y*y)};
            // All audited virtual Head attachments add this native translation offset.
            const Vec target{pivot[0] + offset[0], pivot[1] + 0.2f + offset[1], pivot[2] + offset[2]};
            Write(il, transform, {target[0] - forward[0]*distance, target[1] - forward[1]*distance,
                                  target[2] - forward[2]*distance}, aim);
            fixture.originalPosition = position;
            fixture.originalRotation = rotation;
            fixture.writtenPosition = il.ReadValue<Vec>(getPosition, transform);
            fixture.writtenRotation = il.ReadValue<Quat>(getRotation, transform);
            fixture.leased = true;
        }
    }

    void Reset(UnityIl2CppBridge& il) {
        Apply(il, nullptr);
        for (auto& fixture : fixtures)
            if (fixture.component) il.gcFree(fixture.component);
        fixtures.clear();
        if (virtualHead) il.gcFree(virtualHead);
        virtualHead = nullptr;
    }
};

}

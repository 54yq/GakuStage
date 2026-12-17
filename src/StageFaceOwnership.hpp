#pragma once
#include "StageHeadHold.hpp"

namespace GakuStage {
class StageFaceOwnership {
    friend struct SceneDriverTest;
    actor_parameter_probe::Reflection sceneFields;
    struct SceneToggle {
        void* object{};
        void* field{};
        uint8_t original{}, wanted{};
    };
    struct Talk {
        void* handle{};
        void *getEnabled{}, *setEnabled{}, *getAdditiveDisabled{}, *setAdditiveDisabled{};
        bool enabled{}, additiveDisabled{};
    };
    struct Weight { int index; float original, sampled; bool eye; };
    struct Slot {
        int actor{};
        void* face{};
        bool captured{}, nativeOnly{};
        bool ownsEyes{};
        double sampleTime{}, lastEyeRepair{-1.};
        unsigned eyeRepairs{};
        std::vector<Weight> weights;
        std::array<Talk, 2> talk;
        std::array<SceneToggle, 2> talkFields;
        std::array<SceneToggle, 2> blinkFields;
    };
    std::array<Slot, nativeActorSlots> slots;
    void* nameGetter{};
    void (*writeField)(void*, void*, void*){};
    uint32_t (*fieldFlags)(void*){};

    void ReleaseToggle(UnityIl2CppBridge& il, SceneToggle& toggle) const {
        if (!toggle.object) return;
        const auto& reflect=sceneFields;
        auto* object = il.gcTarget(toggle.object);
        if (object && reflect.readField && writeField) {
            uint8_t current{};
            reflect.readField(object, toggle.field, &current);
            if (current == toggle.wanted && current != toggle.original)
                writeField(object, toggle.field, &toggle.original);
        }
        il.gcFree(toggle.object);
        toggle = {};
    }

    bool HoldToggle(UnityIl2CppBridge& il, const actor_parameter_probe::Reflection& reflect,
                    SceneToggle& toggle, void* object, const char* fieldName, uint8_t wanted) {
        if (toggle.object && il.gcTarget(toggle.object) != object) ReleaseToggle(il, toggle);
        if (!object || !fieldFlags || !writeField || !reflect.readField) return false;
        if (!toggle.object) {
            int kind{};
            auto* field = reflect.Field(object, fieldName, kind);
            if (!field || kind != 0x02 || (fieldFlags(field) & (0x10u | 0x20u))) return false;
            auto* handle = il.gcNew(object, false);
            if (!handle) return false;
            uint8_t original{};
            reflect.readField(object, field, &original);
            toggle = {handle, field, original, wanted};
        }
        uint8_t current{};
        reflect.readField(object, toggle.field, &current);
        if (current != wanted) writeField(object, toggle.field, &wanted);
        return true;
    }

    static void* SceneTalk(const actor_parameter_probe::Reflection& reflect, void* controller, const char* name) {
        int kind{};
        auto* field = reflect.Field(controller, name, kind);
        if (!field || (kind != 0x12 && kind != 0x15 && kind != 0x1c)) return nullptr;
        void* result{};
        reflect.readField(controller, field, &result);
        return result;
    }

    static void WriteBool(UnityIl2CppBridge& il, void* object, void* get, void* set, bool wanted) {
        if (!object || !get || !set || il.ReadValue<bool>(get, object, wanted) == wanted) return;
        void* args[]{&wanted};
        il.InvokeSetter(set, object, args);
    }

    static void ReleaseTalk(UnityIl2CppBridge& il, Talk& talk) {
        if (!talk.handle) return;
        auto* object = il.gcTarget(talk.handle);
        WriteBool(il, object, talk.getEnabled, talk.setEnabled, talk.enabled);
        WriteBool(il, object, talk.getAdditiveDisabled, talk.setAdditiveDisabled, talk.additiveDisabled);
        il.gcFree(talk.handle);
        talk = {};
    }

    void SuppressSceneFace(UnityIl2CppBridge& il, Slot& slot, void* controller,
                           bool blink = true, bool mouth = true) {
        if (!controller) return;
        const auto& reflect=sceneFields;
        if (blink) {
            auto* facial = reflect.Object(controller, "_facial");
            HoldToggle(il, reflect, slot.blinkFields[0], facial, "useBlink", 0);
            HoldToggle(il, reflect, slot.blinkFields[1], facial, "autoBlinkDisabled", 1);
        }
        if (!mouth) return;
        constexpr const char* fields[]{"_talk", "_criTalk"};
        for (size_t i = 0; i < slot.talk.size(); ++i) {
            auto* object = SceneTalk(reflect, controller, fields[i]);
            auto& talk = slot.talk[i];
            if (talk.handle && il.gcTarget(talk.handle) != object) ReleaseTalk(il, talk);
            if (!talk.handle && object && reflect.objectClass) {
                auto* klass = reflect.objectClass(object);
                auto* getEnabled = il.classGetMethod(klass, "get_TalkEnabled", 0);
                auto* setEnabled = il.classGetMethod(klass, "set_TalkEnabled", 1);
                if (!getEnabled || !setEnabled) {
                    HoldToggle(il, reflect, slot.talkFields[i], object, "_talkEnabled", 0);
                    continue;
                }
                auto* pin = il.gcNew(object, false);
                if (!pin) continue;
                auto* getAdditive = il.classGetMethod(klass, "get_AutoAdditiveDisabled", 0);
                auto* setAdditive = il.classGetMethod(klass, "set_AutoAdditiveDisabled", 1);
                talk = {pin, getEnabled, setEnabled, getAdditive, setAdditive,
                    il.ReadBool(getEnabled, object), il.ReadBool(getAdditive, object)};
            }
            if (!talk.handle) HoldToggle(il, reflect, slot.talkFields[i], object, "_talkEnabled", 0);
            else ReleaseToggle(il, slot.talkFields[i]);
            WriteBool(il, object, talk.getEnabled, talk.setEnabled, false);
            WriteBool(il, object, talk.getAdditiveDisabled, talk.setAdditiveDisabled, true);
        }
    }

    void Release(UnityIl2CppBridge& il, const StageHeadHold& api, Slot& slot) const {
        if (slot.face) {
            auto* face = il.gcTarget(slot.face);
            if (face && slot.captured && (!api.alive || api.Exists(il, face))) {
                for (const auto& weight : slot.weights)
                    if (std::abs(api.ReadFaceWeight(il, face, weight.index) - weight.sampled) <= 0.001f)
                        api.ApplyFaceWeight(il, face, weight.index, weight.original);
            }
            il.gcFree(slot.face);
        }
        for (auto& talk : slot.talk) ReleaseTalk(il, talk);
        for (auto& field : slot.talkFields) ReleaseToggle(il, field);
        for (auto& field : slot.blinkFields) ReleaseToggle(il, field);
        slot = {};
    }

public:
    // External clips write their own weights. Only guard the channels they bind.
    struct ExternalChannels {
        Slot slot;
        bool blink{}, mouth{};
    };

    void HoldExternal(UnityIl2CppBridge& il, ExternalChannels& channels, void* controller) {
        if (channels.blink || channels.mouth)
            SuppressSceneFace(il, channels.slot, controller, channels.blink, channels.mouth);
    }

    void ReleaseExternal(UnityIl2CppBridge& il, const StageHeadHold& api, ExternalChannels& channels) {
        Release(il, api, channels.slot);
        channels.blink = channels.mouth = false;
    }

    void Resolve() {
        sceneFields=actor_parameter_probe::Reflection{};
        if (auto* assembly = GetModuleHandleW(L"GameAssembly.dll")) {
            writeField = reinterpret_cast<decltype(writeField)>(GetProcAddress(assembly, "il2cpp_field_set_value"));
            fieldFlags = reinterpret_cast<decltype(fieldFlags)>(GetProcAddress(assembly, "il2cpp_field_get_flags"));
        }
    }

    std::string Status() const {
        size_t blinkActors = 0, talkChannels = 0, eyeActors = 0;
        std::string repairs;
        for (const auto& slot : slots) {
            if (slot.ownsEyes) ++eyeActors;
            if (slot.eyeRepairs) {
                if (!repairs.empty()) repairs += ',';
                repairs += R"({"actor":)" + std::to_string(slot.actor) +
                    R"(,"writes":)" + std::to_string(slot.eyeRepairs) +
                    R"(,"lastTime":)" + std::to_string(slot.lastEyeRepair) + "}";
            }
            if (slot.blinkFields[0].object || slot.blinkFields[1].object) ++blinkActors;
            for (size_t i = 0; i < slot.talk.size(); ++i)
                if (slot.talk[i].handle || slot.talkFields[i].object) ++talkChannels;
        }
        return R"({"blinkActors":)" + std::to_string(blinkActors) +
            R"(,"talkChannels":)" + std::to_string(talkChannels) +
            R"(,"eyeActors":)" + std::to_string(eyeActors) +
            R"(,"eyeRepairs":[)" + repairs + "]}";
    }

    void Clear(UnityIl2CppBridge& il, const StageHeadHold& api) {
        for (auto& slot : slots) Release(il, api, slot);
    }

    bool OwnsEyes(size_t index, int actor) const {
        return actor && slots[index].actor == actor && slots[index].ownsEyes;
    }

    template<class HasCurve>
    void Prepare(UnityIl2CppBridge& il, const StageHeadHold& api, size_t index, int actor,
                 void* root, void* controller, HasCurve hasCurve, bool nativeOnly = false) {
        auto& slot = slots[index];
        auto* face = api.FindFaceModel(il, root);
        if (slot.actor != actor || (slot.face && il.gcTarget(slot.face) != face))
            Release(il, api, slot);
        slot.actor = actor;
        slot.nativeOnly = nativeOnly;
        // nativeOnly excludes blend-shape replay, not photographic drivers.
        SuppressSceneFace(il, slot, controller);
        if (!face || slot.face) return;
        if (!nameGetter) {
            auto* klass = il.FindClass("VL.FaceSystem", "VLActorFaceModel");
            if (klass) nameGetter = il.FindMethodWithParams(klass, "GetBlendShapeName", 1, "Int32");
        }
        if (!nameGetter) return;
        const int count = api.FaceWeightCount(il, face);
        if (!count) return; // The model may still be initializing.
        slot.face = il.gcNew(face, false);
        if (!slot.face) return;
        for (int channel = 0; channel < count; ++channel) {
            void* args[]{&channel};
            const auto name = LiveBundleMountRunner::ReadString(il.Invoke(nameGetter, face, args));
            // Native clips drive the model directly, without an extra LiveFace curve table.
            // Leave view-dependent corrections and character-specific shapes alone.
            const bool eye = name.starts_with(L"b_eye.") || name.starts_with(L"b_eyes.") ||
                             name.starts_with(L"b_iris.");
            if (!eye && !name.starts_with(L"b_brow.") && !name.starts_with(L"b_mouth.")) continue;
            const auto weight = api.ReadFaceWeight(il, face, channel);
            if (!std::isfinite(weight)) continue;
            slot.ownsEyes |= eye;
            if (!hasCurve(channel)) slot.weights.push_back({channel, weight, weight, eye});
        }
    }

    void HoldNativeScene(UnityIl2CppBridge& il, int actor, void* controller) {
        if (!actor || !controller) return;
        for (auto& slot : slots)
            if (slot.nativeOnly && slot.actor == actor)
                SuppressSceneFace(il, slot, controller);
    }

    void Capture(UnityIl2CppBridge& il, const StageHeadHold& api, double seconds) {
        for (auto& slot : slots) {
            auto* face = slot.face ? il.gcTarget(slot.face) : nullptr;
            if (!face || (slot.nativeOnly && api.alive && !api.Exists(il, face))) continue;
            for (auto& weight : slot.weights) weight.sampled = api.ReadFaceWeight(il, face, weight.index);
            slot.sampleTime = seconds;
            slot.captured = true;
        }
    }

    void Apply(UnityIl2CppBridge& il, const StageHeadHold& api, int actor = 0, void* controller = nullptr) {
        for (auto& slot : slots) {
            if (slot.nativeOnly || !slot.actor || (actor && actor != slot.actor)) continue;
            if (controller) SuppressSceneFace(il, slot, controller);
            auto* face = slot.face && slot.captured ? il.gcTarget(slot.face) : nullptr;
            if (!face) continue;
            for (const auto& weight : slot.weights) {
                if (!std::isfinite(weight.sampled)) continue;
                bool changed{};
                api.ApplyFaceWeight(il, face, weight.index, weight.sampled, &changed);
                if (changed && weight.eye) {
                    ++slot.eyeRepairs;
                    slot.lastEyeRepair = slot.sampleTime;
                }
            }
        }
    }
};
}

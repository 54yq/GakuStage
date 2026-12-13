#pragma once
#include "UnityStageRuntime.hpp"
#include "ActorLayout.hpp"
#include "ExternalPackages.hpp"
#include <GakuBurstBridge.h>
#include <array>
#include <cmath>
#include <filesystem>
#include <string>

namespace GakuStage {

class StageMotionBridge {
    static constexpr int kHumanBoneCount = 55;
    struct Slot {
        GbbContext context{};
        int contextOwnerId{};
        bool retirementPending{};
        int actorId{};
        void* animatorHandle{};
        std::array<void*, kHumanBoneCount> boneHandles{};
        uint64_t published{};
        uint64_t matched{};
        const char* status{"idle"};
        int publishResult{};
        bool attempted{};
        bool statusRead{};
        GbbStatus bridgeStatus{};
        uint32_t boneCount{};
        int duplicateBone{-1}, duplicateOf{-1}, invalidRotationBone{-1};
        bool hasHead{}, hasHips{};
    };

    GbbApiV3 api{};
    bool apiAttempted{};
    bool apiReady{};
    void *frameCount{}, *getChild{}, *getBone{}, *getAnimatorType{};
    void *localPos{}, *localRot{}, *worldPos{}, *worldRot{}, *objectAlive{};
    std::array<Slot, nativeActorSlots> slots{};

    static bool FiniteVec(const GbbVector3& v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    }
    static bool FiniteQuat(const GbbQuaternion& q) {
        return std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && std::isfinite(q.w);
    }

    bool EnsureApi(const std::wstring& pluginsDir) {
        if (apiReady) return true;
        if (apiAttempted || pluginsDir.empty()) return false;
        apiAttempted = true;
        const auto bridgePath = (std::filesystem::path(pluginsDir) / L"GakuBurstBridge.dll").wstring();
        auto* bridge = GetModuleHandleW(bridgePath.c_str());
        if (!bridge) {
            bridge = LoadLibraryExW(bridgePath.c_str(), nullptr,
                LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        }
        const auto getApi = bridge ? reinterpret_cast<GbbGetApiV3Fn>(GetProcAddress(bridge, "GakuBurstBridge_GetApi")) : nullptr;
        api = {};
        api.size = sizeof(api);
        api.version = GBB_API_VERSION_V3;
        if (!getApi || getApi(GBB_API_VERSION_V3, &api) != GBB_OK ||
            !api.create_context || !api.publish_context || !api.clear_context || !api.destroy_context) {
            return false;
        }
        apiReady = true;
        return true;
    }

    bool EnsureIl2Cpp(UnityIl2CppBridge& il) {
        if (frameCount && getChild && getBone && getAnimatorType &&
            localPos && localRot && worldPos && worldRot && objectAlive) return true;
        auto* time = il.FindClass("UnityEngine", "Time");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* animator = il.FindClass("UnityEngine", "Animator");
        auto* object = il.FindClass("UnityEngine", "Object");
        if (!time || !transform || !go || !animator || !object) return false;
        frameCount = il.classGetMethod(time, "get_frameCount", 0);
        localPos = il.classGetMethod(transform, "get_localPosition", 0);
        localRot = il.classGetMethod(transform, "get_localRotation", 0);
        worldPos = il.classGetMethod(transform, "get_position", 0);
        worldRot = il.classGetMethod(transform, "get_rotation", 0);
        getChild = il.FindMethodWithParams(go, "GetComponentInChildren", 1, "System.Type");
        getBone = il.FindMethodWithParams(animator, "GetBoneTransform", 1, "HumanBodyBones");
        getAnimatorType = il.typeGetObject(il.classGetType(animator));
        objectAlive = il.FindMethodWithParams(object, "op_Implicit", 1, "UnityEngine.Object");
        return frameCount && getChild && getBone && getAnimatorType &&
               localPos && localRot && worldPos && worldRot && objectAlive;
    }

    void ReleaseHandles(UnityIl2CppBridge& il, Slot& slot) {
        if (slot.animatorHandle) {
            il.gcFree(slot.animatorHandle);
            slot.animatorHandle = nullptr;
        }
        for (auto*& handle : slot.boneHandles) {
            if (handle) {
                il.gcFree(handle);
                handle = nullptr;
            }
        }
        slot.actorId = 0;
    }

    bool BindBones(UnityIl2CppBridge& il, Slot& slot, int actorId, void* root) {
        ReleaseHandles(il, slot);
        auto* owner = root ? il.Invoke(il.mComponentGetGo, root) : nullptr;
        if (!owner) return false;
        void* animatorArgs[]{getAnimatorType};
        auto* animator = il.Invoke(getChild, owner, animatorArgs);
        if (!animator) return false;
        slot.animatorHandle = il.gcNew(animator, false);
        if (!slot.animatorHandle) return false;
        int boundCount = 0;
        for (int id = 0; id < kHumanBoneCount; ++id) {
            void* args[]{&id};
            if (auto* bone = il.Invoke(getBone, animator, args)) {
                slot.boneHandles[static_cast<size_t>(id)] = il.gcNew(bone, false);
                if (slot.boneHandles[static_cast<size_t>(id)]) ++boundCount;
            }
        }
        if (!boundCount) {
            ReleaseHandles(il, slot);
            return false;
        }
        slot.actorId = actorId;
        return true;
    }

public:
    void ClearSlot(UnityIl2CppBridge& il, size_t index, bool retire = false) {
        if (index >= slots.size()) return;
        auto& slot = slots[index];
        if (slot.context && apiReady &&
            (retire || slot.retirementPending || api.clear_context(slot.context, 0) != GBB_OK)) {
            const auto result = api.destroy_context(slot.context);
            slot.retirementPending = result != GBB_OK && result != GBB_E_CONTEXT;
            if (!slot.retirementPending) {
                slot.context = 0;
                slot.contextOwnerId = 0;
            }
        }
        ReleaseHandles(il, slot);
        slot.published = 0;
        slot.matched = 0;
        slot.status = slot.retirementPending ? "context_destroy_unconfirmed" : "idle";
        slot.attempted = slot.statusRead = false;
        slot.bridgeStatus = {};
        slot.boneCount = 0;
        slot.duplicateBone = slot.duplicateOf = slot.invalidRotationBone = -1;
        slot.hasHead = slot.hasHips = false;
    }

    void ClearAll(UnityIl2CppBridge& il, bool retire = false) {
        for (size_t i = 0; i < slots.size(); ++i) ClearSlot(il, i, retire);
    }

    void ClearForCast(UnityIl2CppBridge& il, const std::array<int, nativeActorSlots>& nextCast) {
        for (size_t i = 0; i < slots.size(); ++i) {
            // Clear removes the published packet but preserves the bridge's actor identity.
            ClearSlot(il, i, slots[i].contextOwnerId != nextCast[i]);
        }
    }

    void Shutdown(UnityIl2CppBridge& il) { ClearAll(il, true); }

    void Publish(UnityIl2CppBridge& il, size_t index, int actorId, void* controller, void* root,
                 double seconds, const std::wstring& pluginsDir, bool externalPose = false, bool packageWind = false) {
        if (index >= slots.size()) return;
        auto& slot = slots[index];
        if (!actorId || !controller || !root) {
            ClearSlot(il, index, true);
            return;
        }
        if (!EnsureApi(pluginsDir) || !EnsureIl2Cpp(il)) {
            slot.status = "bridge_unavailable";
            return;
        }
        if (slot.retirementPending || (slot.context && slot.contextOwnerId != actorId)) {
            ClearSlot(il, index, true);
            if (slot.retirementPending) return;
        }
        if (!slot.context) {
            if (api.create_context(&slot.context) != GBB_OK || !slot.context) {
                slot.status = "context_unavailable";
                return;
            }
            slot.contextOwnerId = actorId;
        }
        if (slot.actorId != actorId || !slot.animatorHandle) {
            if (!BindBones(il, slot, actorId, root)) {
                slot.status = "bones_unavailable";
                return;
            }
        }
        auto* animator = il.gcTarget(slot.animatorHandle);
        void* aliveArgs[]{animator};
        if (!animator || !il.ReadValue<bool>(objectAlive, nullptr, false, aliveArgs)) {
            ClearSlot(il, index, true);
            return;
        }
        GbbFrame frame{};
        frame.size = sizeof(frame);
        frame.version = GBB_API_VERSION;
        // Timeline owns native Live poses. External clips must also reach Swing's input stream.
        frame.flags = externalPose ? (GBB_FRAME_INJECT | (packageWind ? 0u : GBB_FRAME_NO_SCENE_FORCES))
                                   : GBB_FRAME_FILTER_AUTHORED_SCENE_FORCES;
        frame.actor = controller;
        frame.animator = animator;
        frame.clip_time = static_cast<float>(seconds);
        frame.unity_frame = il.ReadValue<int>(frameCount, nullptr, 0);
        for (int id = 0; id < kHumanBoneCount && frame.bone_count < GBB_MAX_BONES; ++id) {
            auto* handle = slot.boneHandles[static_cast<size_t>(id)];
            if (!handle) continue;
            auto* bone = il.gcTarget(handle);
            if (!bone) continue;
            const auto lp = il.ReadValue<GbbVector3>(localPos, bone, {NAN, NAN, NAN});
            const auto lr = il.ReadValue<GbbQuaternion>(localRot, bone, {NAN, NAN, NAN, NAN});
            const auto wp = il.ReadValue<GbbVector3>(worldPos, bone, {NAN, NAN, NAN});
            const auto wr = il.ReadValue<GbbQuaternion>(worldRot, bone, {NAN, NAN, NAN, NAN});
            if (!FiniteVec(lp) || !FiniteQuat(lr)) continue;
            auto& out = frame.bones[frame.bone_count++];
            out.transform = bone;
            out.humanoid_id = id;
            out.local_position = lp;
            out.local_rotation = lr;
            if (FiniteVec(wp) && FiniteQuat(wr)) {
                out.world_position = wp;
                out.world_rotation = wr;
                out.flags = GBB_BONE_WORLD_VALID;
            }
        }
        if (!frame.bone_count) {
            slot.status = "no_valid_bones";
            return;
        }
        slot.boneCount = frame.bone_count;
        slot.duplicateBone = slot.duplicateOf = slot.invalidRotationBone = -1;
        slot.hasHead = slot.hasHips = false;
        for (uint32_t i = 0; i < frame.bone_count; ++i) {
            const auto& b = frame.bones[i];
            slot.hasHead |= b.humanoid_id == 10;
            slot.hasHips |= b.humanoid_id == 0;
            const auto& q = b.local_rotation;
            const auto norm = q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w;
            if (slot.invalidRotationBone < 0 && !(norm >= .5f && norm <= 1.5f))
                slot.invalidRotationBone = b.humanoid_id;
            if (slot.duplicateBone >= 0) continue;
            for (uint32_t j = 0; j < i; ++j) {
                if (frame.bones[j].transform != b.transform) continue;
                slot.duplicateBone = b.humanoid_id;
                slot.duplicateOf = frame.bones[j].humanoid_id;
                break;
            }
        }
        const auto result = api.publish_context(slot.context, &frame);
        slot.attempted = true;
        slot.publishResult = result;
        auto& st = slot.bridgeStatus;
        st = {};
        st.size = sizeof(st);
        st.version = GBB_API_VERSION;
        slot.statusRead = api.get_context_status && api.get_context_status(slot.context, &st) == GBB_OK;
        if (result == GBB_OK) {
            ++slot.published;
            if (slot.statusRead) {
                slot.matched = st.matched_passes;
                slot.status = st.matched_passes || st.swing_calls ? "native_swing_matched" : "native_swing_pending";
            } else {
                slot.status = "native_swing_pending";
            }
        } else if (result == GBB_PENDING) slot.status = "native_swing_pending";
        else slot.status = "native_swing_rejected";
    }

    bool Incompatible(size_t index) const {
        return index>=slots.size() || (slots[index].attempted && slots[index].publishResult==GBB_E_UNAVAILABLE);
    }

    const char* Status(size_t index) const {
        return index < slots.size() ? slots[index].status : "invalid";
    }

    GbbContext EvaluationContext(size_t index, int actor) const {
        if (index >= slots.size()) return 0;
        const auto& slot = slots[index];
        return slot.contextOwnerId == actor && slot.attempted && slot.publishResult == GBB_OK ? slot.context : 0;
    }

    std::string Inspect(size_t index) const {
        if (index >= slots.size()) return "null";
        const auto& slot = slots[index];
        const auto& bridge = slot.bridgeStatus;
        size_t detailLength = 0;
        while (detailLength < sizeof(bridge.detail) && bridge.detail[detailLength]) ++detailLength;
        return std::string(R"({"state":)") + ExternalPackages::JsonString(slot.status) +
            R"(,"contextOwnerId":)" + std::to_string(slot.contextOwnerId) +
            R"(,"publishResult":)" + (slot.attempted ? std::to_string(slot.publishResult) : "null") +
            R"(,"bridgeResult":)" + (slot.statusRead ? std::to_string(bridge.last_result) : "null") +
            R"(,"detail":)" + (slot.statusRead ? ExternalPackages::JsonString(std::string_view(bridge.detail, detailLength)) : "null") +
            R"(,"boneCount":)" + std::to_string(slot.boneCount) +
            R"(,"duplicateBone":)" + std::to_string(slot.duplicateBone) +
            R"(,"duplicateOf":)" + std::to_string(slot.duplicateOf) +
            R"(,"invalidRotationBone":)" + std::to_string(slot.invalidRotationBone) +
            R"(,"hasHead":)" + (slot.hasHead ? "true" : "false") +
            R"(,"hasHips":)" + (slot.hasHips ? "true" : "false") +
            R"(,"matchedPasses":)" + (slot.statusRead ? std::to_string(bridge.matched_passes) : "null") +
            R"(,"swingCalls":)" + (slot.statusRead ? std::to_string(bridge.swing_calls) : "null") +
            R"(,"writes":)" + (slot.statusRead ? std::to_string(bridge.writes) : "null") + '}';
    }
};

} // namespace GakuStage

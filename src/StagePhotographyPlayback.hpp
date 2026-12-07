#pragma once
#include "StageActorParameters.hpp"

namespace GakuStage {
class StagePhotographyPlayback {
    using Vec = std::array<float, 3>;
    using Quat = std::array<float, 4>;
    struct GraphIdentity {
        void* handle{};
        uint32_t version{};
        bool operator==(const GraphIdentity&) const = default;
    };
    struct PlayableTime {
        GraphIdentity identity;
        double time{};
    };
    struct Lease {
        struct BonePose { void* transform{}; Vec position{}; Quat rotation{}; };
        int actor{};
        void* player{};
        void* controller{};
        GraphIdentity graph{};
        int updateMode{-1};
        void* root{};
        void* hips{};
        std::vector<BonePose> pose;
        std::vector<PlayableTime> times;
    };
    std::vector<Lease> leases;

    struct Controller {
        UnityIl2CppBridge& il;
        void* object{};
        const actor_parameter_probe::Reflection reflect;
        void* Method(const char* name) const {
            return object && reflect.objectClass ? il.classGetMethod(reflect.objectClass(object), name, 0) : nullptr;
        }
        bool Is(const char* name) const { return il.ReadBool(Method(name), object); }
        bool Call(const char* name) const { return il.InvokeSetter(Method(name), object, nullptr); }
        bool Restore() const {
            if (!Is("IsValid")) return false;
            if (Is("IsPause") && !Call("Resume")) return false;
            // A stopped controller may have been disposed by the Timeline.
            // Replaying or replacing it here would change the photography action.
            return Is("IsPlaying") && !Is("IsPause");
        }
    };

    struct Graph {
        struct ScopedHandle {
            UnityIl2CppBridge& il;
            void* handle;
            ~ScopedHandle() { il.gcFree(handle); }
        };
        UnityIl2CppBridge& il;
        void* pin{};
        void* klass{};
        GraphIdentity identity{};
        Graph(UnityIl2CppBridge& bridge, void* player) : il(bridge) {
            const actor_parameter_probe::Reflection reflect;
            if (!player || !reflect.objectClass || !reflect.getField || !reflect.readField || !il.objectUnbox) return;
            klass = il.FindClass("UnityEngine.Playables", "PlayableGraph");
            auto* getGraph = il.classGetMethod(reflect.objectClass(player), "GetPlayableGraph", 0);
            auto* boxed = il.Invoke(getGraph, player);
            if (!boxed || !klass || reflect.objectClass(boxed) != klass) return;
            pin = il.gcNew(boxed, true);
            if (!pin) return;
            boxed = il.gcTarget(pin);
            auto* handleField = reflect.getField(klass, "m_Handle");
            auto* versionField = reflect.getField(klass, "m_Version");
            if (!boxed || !handleField || !versionField ||
                !il.ReadBool(il.classGetMethod(klass, "IsValid", 0), Raw())) return;
            reflect.readField(boxed, handleField, &identity.handle);
            reflect.readField(boxed, versionField, &identity.version);
        }
        ~Graph() { if (pin) il.gcFree(pin); }
        Graph(const Graph&) = delete;
        Graph& operator=(const Graph&) = delete;
        void* Raw() const { return pin ? il.objectUnbox(il.gcTarget(pin)) : nullptr; }
        bool Playing() const {
            return identity.handle && il.ReadBool(il.classGetMethod(klass, "IsPlaying", 0), Raw());
        }
        int UpdateMode() const {
            return identity.handle ? il.ReadValue<int>(il.classGetMethod(klass, "GetTimeUpdateMode", 0), Raw(), -1) : -1;
        }
        template<class Visit>
        void VisitPlayables(Visit visit) const {
            if (!identity.handle) return;
            const actor_parameter_probe::Reflection reflect;
            auto* type = il.FindClass("UnityEngine.Playables", "PlayableHandle");
            if (!type || !reflect.getField || !reflect.readField || !reflect.objectClass) return;
            auto* getRoot = il.FindMethodWithParams(klass, "GetRootPlayableInternal", 1, "System.Int32");
            auto* getInput = il.FindMethodWithParams(type, "GetInputHandle", 1, "System.Int32");
            auto* getCount = il.classGetMethod(type, "GetInputCount", 0);
            auto* valid = il.classGetMethod(type, "IsValid", 0);
            auto* handleField = reflect.getField(type, "m_Handle");
            auto* versionField = reflect.getField(type, "m_Version");
            if (!getRoot || !getInput || !getCount || !valid || !handleField || !versionField) return;
            std::vector<GraphIdentity> seen;
            const auto walk = [&](const auto& next, void* boxed, unsigned depth) -> void {
                if (!boxed || depth > 24 || seen.size() >= 256 || reflect.objectClass(boxed) != type) return;
                auto* pin = il.gcNew(boxed, true);
                if (!pin) return;
                ScopedHandle scope{il, pin};
                boxed = il.gcTarget(pin);
                auto* handle = il.objectUnbox(boxed);
                if (!handle || !il.ReadBool(valid, handle)) return;
                GraphIdentity id{};
                reflect.readField(boxed, handleField, &id.handle);
                reflect.readField(boxed, versionField, &id.version);
                if (!id.handle || std::find(seen.begin(), seen.end(), id) != seen.end()) return;
                seen.push_back(id);
                visit(type, handle, id);
                const int count = std::clamp(il.ReadValue<int>(getCount, handle), 0, 64);
                for (int i = 0; i < count; ++i) {
                    void* args[]{&i};
                    next(next, il.Invoke(getInput, handle, args), depth + 1);
                }
            };
            const int count = std::clamp(il.ReadValue<int>(il.classGetMethod(klass, "GetRootPlayableCount", 0), Raw()), 0, 64);
            for (int i = 0; i < count; ++i) {
                void* args[]{&i};
                walk(walk, il.Invoke(getRoot, Raw(), args), 0);
            }
        }

        void RememberTimes(std::vector<PlayableTime>& times) const {
            VisitPlayables([&](void* type, void* handle, GraphIdentity id) {
                const auto time = il.ReadValue<double>(il.classGetMethod(type, "GetTime", 0), handle, NAN);
                if (std::isfinite(time)) times.push_back({id, time});
            });
        }

        void RestoreTimes(const std::vector<PlayableTime>& times) const {
            if (times.empty()) return;
            VisitPlayables([&](void* type, void* handle, GraphIdentity id) {
                const auto found = std::find_if(times.begin(), times.end(),
                    [&](const auto& time) { return time.identity == id; });
                if (found == times.end()) return;
                double seconds = found->time;
                void* args[]{&seconds};
                il.InvokeSetter(il.FindMethodWithParams(type, "SetTime", 1, "System.Double"), handle, args);
            });
        }

        bool Step() const {
            auto* evaluate = il.FindMethodWithParams(klass, "Evaluate", 1, "System.Single");
            float delta = 1.f / 60.f;
            void* args[]{&delta};
            return identity.handle && evaluate && il.InvokeSetter(evaluate, Raw(), args);
        }

        bool Resume(int updateMode) const {
            auto* raw = Raw();
            if (!identity.handle || !raw) return false;
            if (updateMode >= 0 && UpdateMode() != updateMode) {
                void* args[]{&updateMode};
                if (!il.InvokeSetter(il.classGetMethod(klass, "SetTimeUpdateMode", 1), raw, args) ||
                    UpdateMode() != updateMode) return false;
            }
            return Playing() || (il.InvokeSetter(il.classGetMethod(klass, "Play", 0), raw, nullptr) && Playing());
        }
    };

    static void* GetHips(UnityIl2CppBridge& il, void* root) {
        auto* go = root ? il.Invoke(il.mComponentGetGo, root) : nullptr;
        auto* goClass = il.FindClass("UnityEngine", "GameObject");
        auto* animatorClass = il.FindClass("UnityEngine", "Animator");
        if (!go || !goClass || !animatorClass) return nullptr;
        auto* getAnimator = il.FindMethodWithParams(goClass, "GetComponentInChildren", 1, "System.Type");
        void* args[]{il.typeGetObject(il.classGetType(animatorClass))};
        auto* animator = getAnimator && args[0] ? il.Invoke(getAnimator, go, args) : nullptr;
        auto* getBone = il.FindMethodWithParams(animatorClass, "GetBoneTransform", 1, "HumanBodyBones");
        int hips = 0;
        void* boneArgs[]{&hips};
        auto* bone = animator && getBone ? il.Invoke(getBone, animator, boneArgs) : nullptr;
        return bone != root ? bone : nullptr;
    }

    static void RememberPose(UnityIl2CppBridge& il, void* root, Lease& lease) {
        auto* hips = GetHips(il, root);
        // The Timeline's Move driver is outside the Hips subtree.
        // Restore the original root first, then the Move/Hips hierarchy.
        auto* go = hips ? il.Invoke(il.mComponentGetGo, root) : nullptr;
        auto* goClass = il.FindClass("UnityEngine", "GameObject");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        if (!go || !goClass || !transform) return;
        auto* children = il.FindMethodWithParams(goClass, "GetComponentsInChildren", 2, "System.Type", "Boolean");
        auto* readPos = il.classGetMethod(transform, "get_localPosition", 0);
        auto* readRot = il.classGetMethod(transform, "get_localRotation", 0);
        bool inactive = false;
        void* args[]{il.typeGetObject(il.classGetType(transform)), &inactive};
        auto* objects = children && args[0] ? il.Invoke(children, go, args) : nullptr;
        auto* list = objects ? il.gcNew(objects, true) : nullptr;
        if (!list || !readPos || !readRot) {
            if (list) il.gcFree(list);
            return;
        }
        lease.root = il.gcNew(root, false);
        lease.hips = il.gcNew(hips, false);
        if (lease.root && lease.hips && il.arrayLength(objects) <= 2048) {
            auto** entries = reinterpret_cast<void**>(static_cast<char*>(objects) + 32);
            for (uintptr_t i = 0, count = il.arrayLength(objects); i < count; ++i) {
                auto* bone = entries[i];
                if (!bone) continue;
                const auto pos = il.ReadValue<Vec>(readPos, bone, {NAN, NAN, NAN});
                const auto rot = il.ReadValue<Quat>(readRot, bone, {NAN, NAN, NAN, NAN});
                const float norm = rot[0]*rot[0] + rot[1]*rot[1] + rot[2]*rot[2] + rot[3]*rot[3];
                if (!(norm >= .5f && norm <= 1.5f) ||
                    !std::all_of(pos.begin(), pos.end(), [](float v) { return std::isfinite(v); })) continue;
                if (auto* handle = il.gcNew(bone, false)) lease.pose.push_back({handle, pos, rot});
            }
        }
        il.gcFree(list);
    }

    static bool RestorePose(UnityIl2CppBridge& il, const Lease& lease) {
        auto* root = lease.root ? il.gcTarget(lease.root) : nullptr;
        auto* hips = lease.hips ? il.gcTarget(lease.hips) : nullptr;
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* object = il.FindClass("UnityEngine", "Object");
        if (!root || !hips || !transform || !object || lease.pose.empty()) return false;
        auto* alive = il.FindMethodWithParams(object, "op_Implicit", 1, "UnityEngine.Object");
        void* rootArgs[]{root};
        if (!il.ReadValue<bool>(alive, nullptr, false, rootArgs) || GetHips(il, root) != hips) return false;
        auto* position = il.classGetMethod(transform, "set_localPosition", 1);
        auto* rotation = il.classGetMethod(transform, "set_localRotation", 1);
        if (!position || !rotation) return false;
        bool hipsRestored = false;
        for (const auto& pose : lease.pose) {
            auto* bone = il.gcTarget(pose.transform);
            void* aliveArgs[]{bone};
            if (!bone || !il.ReadValue<bool>(alive, nullptr, false, aliveArgs)) continue;
            auto pos = pose.position;
            auto rot = pose.rotation;
            void* posArgs[]{pos.data()};
            void* rotArgs[]{rot.data()};
            const bool posOk = il.InvokeSetter(position, bone, posArgs);
            const bool rotOk = il.InvokeSetter(rotation, bone, rotArgs);
            if (bone == hips) hipsRestored = posOk && rotOk;
        }
        return hipsRestored;
    }

public:
    static bool IsPlaying(UnityIl2CppBridge& il, void* player) {
        return Graph(il, player).Playing();
    }

    uint32_t restored{};
    uint32_t unavailable{};
    uint32_t controllerRestored{};
    uint32_t controllerUnavailable{};
    uint32_t posesRestored{};
    uint32_t posesUnavailable{};

    void Remember(UnityIl2CppBridge& il, int actor, void* player, void* root) {
        if (!actor || std::any_of(leases.begin(), leases.end(), [actor](const Lease& lease) { return lease.actor == actor; }))
            return;
        const Graph graph(il, player);
        if (graph.Playing()) {
            if (auto* pin = il.gcNew(player, false)) {
                const actor_parameter_probe::Reflection reflect;
                auto* getBase = player && reflect.objectClass ? il.classGetMethod(
                    reflect.objectClass(player), "GetPlayingBaseController", 0) : nullptr;
                const Controller controller{il, il.Invoke(getBase, player)};
                auto* savedController = controller.Is("IsValid") && controller.Is("IsPlaying") && !controller.Is("IsPause")
                    ? il.gcNew(controller.object, false) : nullptr;
                Lease lease{actor, pin, savedController, graph.identity, graph.UpdateMode()};
                graph.RememberTimes(lease.times);
                RememberPose(il, root, lease);
                leases.push_back(std::move(lease));
            }
        }
    }

    template<size_t Count, class Reset>
    void ReleaseUnselected(UnityIl2CppBridge& il, const std::array<int, Count>& selected, Reset reset) {
        std::erase_if(leases, [&](const Lease& lease) {
            if (std::find(selected.begin(), selected.end(), lease.actor) != selected.end()) return false;
            const Graph graph(il, il.gcTarget(lease.player));
            const bool sameGraph = graph.identity == lease.graph;
            if (sameGraph) graph.RestoreTimes(lease.times);
            if (lease.controller) {
                const Controller controller{il, il.gcTarget(lease.controller)};
                if (sameGraph && controller.Restore()) ++controllerRestored;
                else ++controllerUnavailable;
                il.gcFree(lease.controller);
            }
            const bool posed = sameGraph && RestorePose(il, lease);
            if (posed) ++posesRestored;
            else ++posesUnavailable;
            const bool resetDone = posed && reset(lease.actor);
            if (sameGraph && graph.Resume(lease.updateMode)) {
                ++restored;
                if (resetDone) graph.Step();
            } else ++unavailable;
            for (const auto& bone : lease.pose) il.gcFree(bone.transform);
            if (lease.hips) il.gcFree(lease.hips);
            if (lease.root) il.gcFree(lease.root);
            il.gcFree(lease.player);
            return true;
        });
    }

    template<size_t Count>
    void ReleaseUnselected(UnityIl2CppBridge& il, const std::array<int, Count>& selected) {
        ReleaseUnselected(il, selected, [](int) { return false; });
    }

    void ReleaseAll(UnityIl2CppBridge& il) {
        ReleaseUnselected(il, std::array<int, 0>{});
    }
};
}

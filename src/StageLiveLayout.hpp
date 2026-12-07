#pragma once
#include "ActorLayout.hpp"
#include "StageLiveHeight.hpp"

namespace GakuStage {

class StageLiveLayout {
    using Vec = std::array<float, 3>;
    using Quat = std::array<float, 4>;
    struct Lease {
        StageLiveHeight height;
        void *controller{}, *photoLocator{}, *root{};
        Vec position{};
        Quat rotation{};
        bool active{};
    };
    std::array<Lease, nativeActorSlots> leases{};
    std::array<void*, nativeActorSlots> locators{};
    void *layoutTrack{}, *layoutPlayer{}, *layoutObject{}, *originalBinding{}, *photoPresenter{};
    void *getLocators{}, *setLayout{}, *getBuilt{}, *getPhotoActor{}, *getController{}, *getPhotoLayout{}, *getLayout{};
    void *getBinding{}, *setBinding{}, *clearBinding{}, *setActive{}, *getActive{}, *alive{};
    void *getPosition{}, *getRotation{}, *setPose{}, *getBuilderPlayable{}, *getHandle{}, *isHandleValid{};
    bool correctHeight{}, activated{}, changedBinding{};
    const char* availability = "live_layout_missing";

    static void* Method(UnityIl2CppBridge& il, void* type, const char* name, int argc = 0) {
        return type ? il.classGetMethod(type, name, argc) : nullptr;
    }
    static void Drop(UnityIl2CppBridge& il, void*& handle) {
        if (handle) il.gcFree(std::exchange(handle, nullptr));
    }
    static void* Target(UnityIl2CppBridge& il, void* handle) { return handle ? il.gcTarget(handle) : nullptr; }
    bool Alive(UnityIl2CppBridge& il, void* object) const {
        void* args[]{object};
        return object && il.ReadValue<bool>(alive, nullptr, false, args);
    }
    bool SetLayout(UnityIl2CppBridge& il, void* controller, void* locator) const {
        void* args[]{locator};
        return Alive(il, locator) && il.InvokeSetter(setLayout, controller, args);
    }

public:
    struct PhotoSlot {
        void* controller{};
        void* locator{};
        void* player{};
        void* body{};
    };

    void Resolve(UnityIl2CppBridge& il, void* timeline, void* director, void* track,
                 const std::array<int, nativeActorSlots>& indices) {
        auto* timelineType = il.FindClass("Campus.Common.Live", "CampusLiveTimelineController");
        auto* layoutType = il.FindClass("Campus.Common", "CampusActorLayout");
        auto* directorType = il.FindClass("UnityEngine.Playables", "PlayableDirector");
        auto* photoType = il.FindClass("Campus.Photography", "Photography3DPresenter");
        auto* photoActor = il.FindClass("Campus.Photography", "PhotographyActor");
        auto* photoLayout = il.FindClass("Campus.Common", "CampusPhotographySceneLayout");
        auto* controller = il.FindClass("Campus.Common", "CampusActorController");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* unityObject = il.FindClass("UnityEngine", "Object");
        actor_parameter_probe::Reflection reflect;
        if (!reflect.objectClass) return;
        getLocators = Method(il, layoutType, "GetDataTransforms");
        setLayout = il.FindMethodWithParams(controller, "SetActorLayout", 1, "Transform");
        getPhotoActor = il.FindMethodWithParams(photoType, "GetPhotographyActor", 1, "Int32");
        getBuilt = Method(il, photoActor, "get_IsActorBuilt");
        getController = Method(il, photoActor, "get_Actor");
        getPhotoLayout = Method(il, photoType, "get_CurrentSceneLayout");
        getLayout = Method(il, photoLayout, "get_ActorLayout");
        alive = Method(il, unityObject, "op_Implicit", 1);
        if (!timeline || !director || !track) return;
        getBinding = Method(il, directorType, "GetGenericBinding", 1);
        setBinding = Method(il, directorType, "SetGenericBinding", 2);
        clearBinding = Method(il, directorType, "ClearGenericBinding", 1);
        setActive = Method(il, go, "SetActive", 1);
        getActive = Method(il, go, "get_activeSelf");
        auto* getActiveInHierarchy = Method(il, go, "get_activeInHierarchy");
        getPosition = Method(il, transform, "get_position");
        getRotation = Method(il, transform, "get_rotation");
        setPose = Method(il, transform, "SetPositionAndRotation", 2);
        getBuilderPlayable = Method(il, il.FindClass("ActorAnimation", "CampusActorAnimationBuilder"), "get_playable");
        getHandle = Method(il, il.FindClass("UnityEngine.Animations", "AnimationScriptPlayable"), "GetHandle");
        isHandleValid = Method(il, il.FindClass("UnityEngine.Playables", "PlayableHandle"), "IsValid");
        auto* getHeight = Method(il, timelineType, "get_IsCmmnHeightCorrectionNeededForActorSwing");
        auto* layout = timeline ? il.Invoke(Method(il, timelineType, "get_actorLayout"), timeline) : nullptr;
        auto* player = layout ? il.Invoke(Method(il, layoutType, "get_player"), layout) : nullptr;
        auto* layoutGo = layout ? il.Invoke(il.mComponentGetGo, layout) : nullptr;
        auto* playerType = il.FindClass("VL.Animation", "MotionDefinePlayer");
        if (!getLocators || !setLayout || !getBinding || !setBinding || !clearBinding || !setActive || !getActive ||
            !getActiveInHierarchy || !alive || !getPosition || !getRotation || !setPose || !getBuilderPlayable ||
            !getHandle || !isHandleValid || !getHeight || !layoutGo || !player || reflect.objectClass(player) != playerType) return;

        auto* trackType = il.FindClass("VL.Animation.Timeline", "MotionDefinePlayerTimelineTrack");
        auto* baseTrack = il.FindClass("UnityEngine.Timeline", "TrackAsset");
        auto* clipType = il.FindClass("UnityEngine.Timeline", "TimelineClip");
        auto* getAsset = Method(il, clipType, "get_asset");
        auto* clips = reflect.objectClass(track) == trackType && !il.ReadValue<bool>(Method(il, baseTrack,
            "get_mutedInHierarchy"), track, true) ? il.Invoke(Method(il, baseTrack, "get_clips"), track) : nullptr;
        auto* clipPin = clips ? il.gcNew(clips, true) : nullptr;
        bool hasMotion = false;
        if (clipPin) {
            auto** items = reinterpret_cast<void**>(static_cast<char*>(il.gcTarget(clipPin)) + 32);
            auto* layoutMotion = il.FindClass("Campus.Common", "LayoutMotionDefine");
            for (uintptr_t i = 0, count = il.arrayLength(clips); i < count; ++i) {
                auto* motion = items[i] ? reflect.Object(il.Invoke(getAsset, items[i]), "motion") : nullptr;
                if (Alive(il, motion) && reflect.objectClass(motion) == layoutMotion) hasMotion = true;
            }
            il.gcFree(clipPin);
        }
        if (!hasMotion) {
            availability = "live_layout_motion_missing";
            return;
        }

        auto* array = il.Invoke(getLocators, layout);
        auto* pin = array ? il.gcNew(array, true) : nullptr;
        if (!pin) return;
        auto** items = reinterpret_cast<void**>(static_cast<char*>(il.gcTarget(pin)) + 32);
        for (size_t i = 0; i < indices.size(); ++i) {
            const int index = indices[i];
            if (index >= 0 && static_cast<uintptr_t>(index) < il.arrayLength(array) && Alive(il, items[index]))
                locators[i] = il.gcNew(items[index], false);
        }
        il.gcFree(pin);
        if (std::none_of(locators.begin(), locators.end(), [](void* item) { return item != nullptr; })) return;

        correctHeight = il.ReadBool(getHeight, timeline);
        layoutObject = il.gcNew(layoutGo, false);
        layoutPlayer = il.gcNew(player, false);
        layoutTrack = il.gcNew(track, false);
        void* trackArgs[]{track};
        auto* original = il.Invoke(getBinding, director, trackArgs);
        if (original) originalBinding = il.gcNew(original, false);
        if (!layoutObject || !layoutPlayer || !layoutTrack || (original && !originalBinding)) return;
        if (!il.ReadBool(getActive, layoutGo)) {
            bool enable = true;
            void* activeArgs[]{&enable};
            activated = il.InvokeSetter(setActive, layoutGo, activeArgs);
        }
        if (!il.ReadBool(getActiveInHierarchy, layoutGo)) return;
        void* bindArgs[]{track, player};
        if (original != player) changedBinding = il.InvokeSetter(setBinding, director, bindArgs);
        if (il.Invoke(getBinding, director, trackArgs) == player) availability = nullptr;
    }

    std::array<PhotoSlot, nativeActorSlots> ReadPhotoSlots(UnityIl2CppBridge& il, int scene) {
        std::array<PhotoSlot, nativeActorSlots> slots{};
        if (!getPhotoLayout || !getPhotoActor || !getBuilt || !getController || !getLayout || !getLocators) return slots;
        auto* presenter = Target(il, photoPresenter);
        if (!Alive(il, presenter) || il.ReadSceneHandle(il.Invoke(il.mComponentGetGo, presenter)) != scene) {
            Drop(il, photoPresenter);
            auto* type = il.FindClass("Campus.Photography", "Photography3DPresenter");
            bool inactive = false;
            void* args[]{type ? il.typeGetObject(il.classGetType(type)) : nullptr, &inactive};
            auto* array = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
            auto* pin = array ? il.gcNew(array, true) : nullptr;
            if (!pin) return slots;
            auto** items = reinterpret_cast<void**>(static_cast<char*>(il.gcTarget(pin)) + 32);
            presenter = nullptr;
            for (uintptr_t i = 0, count = il.arrayLength(array); i < count; ++i) {
                if (il.ReadSceneHandle(il.Invoke(il.mComponentGetGo, items[i])) != scene) continue;
                if (presenter) { presenter = nullptr; break; }
                presenter = items[i];
            }
            if (presenter) photoPresenter = il.gcNew(presenter, false);
            il.gcFree(pin);
        }
        if (!presenter) return slots;
        // Photography teardown can leave the presenter alive while its scene layout is already gone.
        auto* photo = il.Invoke(getPhotoLayout, presenter);
        auto* layout = photo ? il.Invoke(getLayout, photo) : nullptr;
        auto* array = layout ? il.Invoke(getLocators, layout) : nullptr;
        auto* pin = array ? il.gcNew(array, true) : nullptr;
        auto** items = pin ? reinterpret_cast<void**>(static_cast<char*>(il.gcTarget(pin)) + 32) : nullptr;
        const actor_parameter_probe::Reflection reflect;
        int kind{};
        auto* actorsField = reflect.Field(presenter, "_actors", kind);
        void* actorArray{};
        if (actorsField && kind == 0x1d) reflect.readField(presenter, actorsField, &actorArray);
        const auto count = actorArray ? std::min(slots.size(), static_cast<size_t>(il.arrayLength(actorArray))) : 0u;
        auto* getPlayer = Method(il, il.FindClass("Campus.Common", "CampusActorController"), "GetAnimationPlayerObject");
        for (int i = 0; i < static_cast<int>(count); ++i) {
            void* args[]{&i};
            auto* photoActor = il.Invoke(getPhotoActor, presenter, args);
            auto* controller = photoActor && il.ReadBool(getBuilt, photoActor) ? il.Invoke(getController, photoActor) : nullptr;
            slots[i].controller = Alive(il, controller) ? controller : nullptr;
            if (slots[i].controller) slots[i].player = il.Invoke(getPlayer, slots[i].controller);
            slots[i].body = reflect.Object(slots[i].controller, "_rootBody");
            if (items && static_cast<uintptr_t>(i) < il.arrayLength(array) && Alive(il, items[i])) slots[i].locator = items[i];
        }
        if (pin) il.gcFree(pin);
        return slots;
    }

    bool HasLocator(size_t slot) const { return !availability && locators[slot]; }
    bool Active(size_t slot) const { return leases[slot].active; }
    bool CorrectsHeight() const { return correctHeight; }
    void* Locator(UnityIl2CppBridge& il, size_t slot) const { return Target(il, locators[slot]); }
    void* PhotographyLocator(UnityIl2CppBridge& il, size_t slot) const { return Target(il, leases[slot].photoLocator); }
    void* Controller(UnityIl2CppBridge& il, size_t slot) const { return Target(il, leases[slot].controller); }

    const char* Acquire(UnityIl2CppBridge& il, size_t slot, void* controller, void* animation, void* player,
                        void* root, void* photoLocator) {
        if (availability) return availability;
        if (!HasLocator(slot)) return "live_locator_missing";
        if (!Alive(il, controller) || !Alive(il, animation) || !Alive(il, player) || !Alive(il, root) ||
            !Alive(il, photoLocator)) return "photography_locator_unavailable";
        const auto validJob = [&] {
            actor_parameter_probe::Reflection reflect;
            auto* builder = reflect.Object(animation, "_builder");
            auto* playable = builder ? il.Invoke(getBuilderPlayable, builder) : nullptr;
            auto* handle = playable ? il.Invoke(getHandle, il.objectUnbox(playable)) : nullptr;
            return handle && il.ReadBool(isHandleValid, il.objectUnbox(handle));
        };
        if (!validJob()) return "actor_animation_job_unavailable";
        auto& lease = leases[slot];
        lease.controller = il.gcNew(controller, false);
        lease.photoLocator = il.gcNew(photoLocator, false);
        lease.root = il.gcNew(root, false);
        lease.position = il.ReadValue<Vec>(getPosition, root, {NAN, NAN, NAN});
        lease.rotation = il.ReadValue<Quat>(getRotation, root);
        const char* reason = nullptr;
        if (!lease.controller || !lease.photoLocator || !lease.root) reason = "actor_lease_unavailable";
        else if (!lease.height.Apply(il, controller, animation, player, correctHeight)) reason = "live_height_unavailable";
        else if (!validJob() || !SetLayout(il, controller, Locator(il, slot))) reason = "native_layout_set_failed";
        if (reason) Release(il, slot);
        else lease.active = true;
        return reason;
    }

    bool Reapply(UnityIl2CppBridge& il, size_t slot) const {
        return Active(slot) && SetLayout(il, Target(il, leases[slot].controller), Locator(il, slot));
    }

    void Release(UnityIl2CppBridge& il, size_t slot, void* currentPhotoLocator = nullptr) {
        auto& lease = leases[slot];
        lease.height.Restore(il);
        auto* controller = Target(il, lease.controller);
        if (lease.active && Alive(il, controller)) {
            auto* photo = currentPhotoLocator ? currentPhotoLocator : Target(il, lease.photoLocator);
            if (SetLayout(il, controller, photo)) {
                lease.position = il.ReadValue<Vec>(getPosition, photo, lease.position);
                lease.rotation = il.ReadValue<Quat>(getRotation, photo, lease.rotation);
            }
            auto* root = Target(il, lease.root);
            if (Alive(il, root) && std::isfinite(lease.position[0]) && std::isfinite(lease.position[1]) &&
                std::isfinite(lease.position[2]) && lease.rotation != Quat{}) {
                void* args[]{lease.position.data(), lease.rotation.data()};
                il.InvokeSetter(setPose, root, args);
            }
        }
        Drop(il, lease.controller);
        Drop(il, lease.photoLocator);
        Drop(il, lease.root);
        lease = {};
    }

    void Reset(UnityIl2CppBridge& il, void* director) {
        for (size_t slot = 0; slot < locators.size(); ++slot) {
            Release(il, slot);
            Drop(il, locators[slot]);
        }
        auto* track = Target(il, layoutTrack);
        void* trackArgs[]{track};
        if (changedBinding && director && track && il.Invoke(getBinding, director, trackArgs) == Target(il, layoutPlayer)) {
            auto* original = Target(il, originalBinding);
            void* args[]{track, original};
            il.InvokeSetter(original ? setBinding : clearBinding, director, args);
        }
        if (activated && Alive(il, Target(il, layoutObject))) {
            bool disable = false;
            void* args[]{&disable};
            il.InvokeSetter(setActive, Target(il, layoutObject), args);
        }
        for (auto** handle : {&layoutObject, &layoutPlayer, &layoutTrack, &originalBinding, &photoPresenter}) Drop(il, *handle);
        *this = {};
    }
};

} // namespace GakuStage

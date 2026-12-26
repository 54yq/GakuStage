#pragma once
#include "UnityStageRuntime.hpp"
#include "GkJsonLite.hpp"
#include "ActorLayout.hpp"
#include "StageActorParameters.hpp"
#include <optional>

namespace GakuStage {
class NativeActorProps {
    friend struct SuitcaseTest;
    static constexpr size_t maxSources = 4;
    using Vec3 = std::array<float, 3>;

public:
    struct Normalization {
        Vec3 pivot{}, placementOffset{};
        float factor{1.f};
        void* scaledBone{};
        bool nativePivot{};
    };

private:
    struct UnityConstraint {
        void *klass{}, *sourceCount{}, *getSource{}, *setSource{}, *addSource{};
    };
    struct UnitySource { void* transform{}; float weight{}; };
    struct BoneName { std::string utf8; std::wstring wide; };
    struct Clip {
        double start, end, clipIn, speed;
        void* animation;
        void* nativeTargets{};
        bool adaptScale;
        std::vector<BoneName> bones;
        std::vector<Vec3> authoredWeights;
        std::optional<Vec3> fieldWeights;
        std::vector<std::array<AuthoredScalarCurve, 3>> weightCurves;
    };
    struct Target {
        std::string path;
        std::vector<Clip> clips;
        void *constraint{}, *hand{}, *propTransform{};
        void *uncompensatedReference{}, *referenceSource{}, *suitcaseBase{};
        Vec3 authoredScale{}, writtenScale{}, authoredPosition{}, writtenPosition{};
        void *rail{}, *grip{};
        float railRatio{1.f};
        bool scaleWritten{};
        size_t sampledClip = SIZE_MAX;
        // Scratch state for this tick. Never reuse an inactive target from the last clip.
        size_t activeClip = SIZE_MAX;
        bool boundNow{};
    };
    struct Prop {
        int slot{};
        std::string branch;
        std::string choice, label, displayPath;
        void* prefab{};
        void* fieldTarget{};
        std::vector<Target> targets;
        void* proxy{};
        int actorId{}, failedActor{};
        size_t failedClip = SIZE_MAX;
        const char* failure{};
        bool visible{};
    };
    std::vector<Prop> props;
    bool manualConstraints{};
    std::array<std::string, nativeActorSlots> dropChoices{};
    std::array<UnityConstraint, 3> unityConstraints{};
    void* transformClass{};
    void *anchor{}, *transformType{}, *constraintType{}, *animatorType{};
    void *gameObjectClass{}, *objectClass{}, *create{}, *instantiate{}, *destroy{}, *nameSet{};
    void *goTransform{}, *parentSet{}, *transformFind{}, *getComponent{}, *getDescendants{};
    void *sample{}, *lateUpdate{}, *setActive{}, *addComponent{};
    void *clearSources{}, *addSource{}, *validSourceCount{};
    void *nativeGetBone{}, *nativeActorClass{}, *rendererType{};
    void *getAnimator{}, *getHumanBone{};
    void *campusActorClass{}, *setupNativeSources{}, *nativeTargetsClass{};
    void *stringClass{}, *arraySetValue{};
    std::array<void*, maxSources> sourceFields{};
    std::array<void*, maxSources> weightFields{};
    void *getPosition{}, *setPosition{}, *getLocalScale{}, *setLocalScale{};
    void *getLocalPosition{}, *setLocalPosition{}, *isChildOf{};
    float suitcaseScale = 1.f;
    void* transformPoint{};
    static bool Near(const Vec3& a,const Vec3& b) {
        for(size_t i=0;i<3;++i) if(!(std::abs(a[i]-b[i])<.00001f)) return false;
        return true;
    }
    static Vec3 AuthoredSource(Vec3 source,const Normalization& n,bool inherits) {
        // In native Live only the rig pivot moves. Its siblings never received
        // the displacement that legacy Stage applied to the entire actor root.
        if (n.nativePivot && !inherits) return source;
        for(size_t j=0;j<3;++j)
            source[j]=n.pivot[j]+(source[j]-n.pivot[j])/(inherits?n.factor:1.f)-n.placementOffset[j];
        return source;
    }
    static Vec3 MapBox(Vec3 point,const Normalization& n) {
        for(size_t j=0;j<3;++j)
            point[j]=n.pivot[j]+(point[j]-(n.pivot[j]-n.placementOffset[j]))*n.factor;
        return point;
    }
    float leftHandDistance = -1.f;
    void* (*allocateArray)(void*, uintptr_t){};
    void* (*readObject)(void*, void*){};
    void* (*getClass)(void*){};
    bool (*assignable)(void*, void*){};
    void* (*allocate)(void*){};
    void (*writeField)(void*, void*, void*){};
    void (*writeObjectField)(void*, void*, void*){};
    void *fieldConstraintSource{}, *fieldConstraintWeight{};
    void* executeType{};
    unsigned sampledCount{}, failedCount{}, sourceCount{};
    const char* status = "unavailable";

    static void Release(UnityIl2CppBridge& il, void*& handle) {
        if (handle) il.gcFree(handle);
        handle = nullptr;
    }

    // Only the hkne suitcase has this telescopic chain. Both local scales
    // are identity in the model. Keep the grip rigid while extending the rails.
    static bool FitRails(Vec3& box,const Vec3& span,float lift,float& ratio) {
        if (!Near(span,span) || !std::isfinite(lift) || span[1]<.15f) return false;
        const float extra=lift/span[1];
        if (extra<-.45f || extra>.65f) return false;
        ratio=1.f+extra;
        for (int j=0;j<3;++j) box[j]-=span[j]*extra;
        return true;
    }
    bool SetRails(UnityIl2CppBridge& il,Target& t,float ratio) {
        if (!t.rail || !t.grip) return ratio==1.f;
        auto* rail=il.gcTarget(t.rail);
        auto* grip=il.gcTarget(t.grip);
        if (!rail || !grip) return false;
        const Vec3 bad{NAN,NAN,NAN};
        auto prev=il.ReadValue<Vec3>(getLocalScale,rail,bad);
        auto end=il.ReadValue<Vec3>(getLocalScale,grip,bad);
        if (!Near(prev,prev) || !Near(end,end)) return false;
        Vec3 a{1,ratio,1},b{1,1.f/ratio,1};
        void* ra[]{a.data()}; void* rb[]{b.data()};
        if (!Near(prev,a) && !il.InvokeSetter(setLocalScale,rail,ra)) return false;
        if (!Near(end,b) && !il.InvokeSetter(setLocalScale,grip,rb)) {
            void* undo[]{prev.data()}; il.InvokeSetter(setLocalScale,rail,undo);
            return false;
        }
        t.railRatio=ratio;
        return true;
    }
    bool RestoreSuitcaseScale(UnityIl2CppBridge& il, Target& target) {
        if (target.railRatio!=1.f && !SetRails(il,target,1.f)) return false;
        if (!target.scaleWritten) return true;
        auto* base = il.gcTarget(target.suitcaseBase);
        if (!base) return false;
        const auto current = il.ReadValue<Vec3>(getLocalScale, base, {NAN, NAN, NAN});
        if (!std::all_of(current.begin(), current.end(), [](float value) { return std::isfinite(value); }))
            return false;
        if (Near(current,target.writtenScale)) {
            void* args[]{target.authoredScale.data()};
            if (!il.InvokeSetter(setLocalScale, base, args)) return false;
        }
        const auto local = il.ReadValue<Vec3>(getLocalPosition, base, {NAN, NAN, NAN});
        if (!std::all_of(local.begin(), local.end(), [](float value) { return std::isfinite(value); }))
            return false;
        if (Near(local,target.writtenPosition)) {
            void* args[]{target.authoredPosition.data()};
            if (!il.InvokeSetter(setLocalPosition, base, args)) return false;
        }
        target.scaleWritten = false;
        return true;
    }

    bool ApplySuitcaseScale(UnityIl2CppBridge& il, Target& target, const Normalization& normalization) {
        const auto factor = normalization.factor;
        if (factor == 1.f) {
            if (!RestoreSuitcaseScale(il,target)) return false;
            suitcaseScale=1.f;
            return true;
        }
        auto* base = il.gcTarget(target.suitcaseBase);
        if (!base || !(std::isfinite(factor) && factor > 0.f)) return false;
        const Vec3 invalid{NAN,NAN,NAN};
        auto scaleNow=il.ReadValue<Vec3>(getLocalScale,base,invalid);
        const auto localNow=il.ReadValue<Vec3>(getLocalPosition,base,invalid);
        const auto worldNow=il.ReadValue<Vec3>(getPosition,base,invalid);
        if (!Near(scaleNow,scaleNow) || !Near(localNow,localNow) || !Near(worldNow,worldNow)) return false;
        auto position=worldNow;
        // hkne001 only keys base rotation. Never adopt a perturbed display
        // transform as authored input during a native scale lease.
        const bool fixedBase=normalization.nativePivot && target.scaleWritten && transformPoint;
        if (!fixedBase && (!target.scaleWritten || !Near(scaleNow,target.writtenScale))) target.authoredScale=scaleNow;
        if (!fixedBase && (!target.scaleWritten || !Near(localNow,target.writtenPosition))) target.authoredPosition=localNow;
        else {
            auto* parent=target.propTransform ? il.gcTarget(target.propTransform) : nullptr;
            if (!parent || !transformPoint) return false;
            void* args[]{target.authoredPosition.data()};
            position=il.ReadValue<Vec3>(transformPoint,parent,invalid,args);
        }
        // Map the authored box pose through the same pivot, uniform scale and root
        // placement shift as the actor's rig. The animated children keep their pose.
        const float authoredY=position[1];
        position=MapBox(position,normalization);
        float railRatio=1.f;
        if (normalization.nativePivot && target.rail && target.grip) {
            // The authored wheel origin already follows the raised stage and tilt.
            // Undo only the extra height from magnification along the moving rail.
            auto* rail=il.gcTarget(target.rail);
            auto* grip=il.gcTarget(target.grip);
            if (!rail || !grip) return false;
            auto span=il.ReadValue<Vec3>(getPosition,grip,invalid);
            const auto start=il.ReadValue<Vec3>(getPosition,rail,invalid);
            const auto currentRail=il.ReadValue<Vec3>(getLocalScale,rail,invalid);
            if (!(currentRail[1]>0.f && scaleNow[1]>0.f)) return false;
            for (int j=0;j<3;++j)
                span[j]=(span[j]-start[j])*factor*target.authoredScale[1]/(scaleNow[1]*currentRail[1]);
            FitRails(position,span,position[1]-authoredY,railRatio);
        }
        if (!std::all_of(target.authoredPosition.begin(), target.authoredPosition.end(),
                         [](float value) { return std::isfinite(value); }) ||
            !std::all_of(position.begin(), position.end(), [](float value) { return std::isfinite(value); }))
            return false;
        auto scale = target.authoredScale;
        for (auto& value : scale) value *= factor;
        if (!std::all_of(scale.begin(), scale.end(), [](float value) { return std::isfinite(value); }))
            return false;
        void* args[]{scale.data()};
        const bool resize=!Near(scaleNow,scale);
        if (resize && !il.InvokeSetter(setLocalScale,base,args)) return false;
        void* positionArgs[]{position.data()};
        if (!Near(worldNow,position) && !il.InvokeSetter(setPosition,base,positionArgs)) {
            if (resize) {
                void* restore[]{scaleNow.data()};
                il.InvokeSetter(setLocalScale,base,restore);
            }
            return false;
        }
        target.writtenPosition = il.ReadValue<Vec3>(getLocalPosition, base, {NAN, NAN, NAN});
        target.writtenScale = il.ReadValue<Vec3>(getLocalScale, base, {NAN, NAN, NAN});
        target.scaleWritten = true;
        if (!SetRails(il,target,railRatio)) { RestoreSuitcaseScale(il,target); return false; }
        suitcaseScale = target.authoredScale[0] != 0.f ? target.writtenScale[0] / target.authoredScale[0] : factor;
        return std::isfinite(suitcaseScale);
    }

    void ReleaseReference(UnityIl2CppBridge& il, Target& target) {
        if (auto* reference = target.uncompensatedReference ? il.gcTarget(target.uncompensatedReference) : nullptr) {
            void* args[]{il.Invoke(il.mComponentGetGo, reference)};
            if (args[0]) il.Invoke(destroy, nullptr, args);
        }
        Release(il, target.uncompensatedReference);
        Release(il, target.referenceSource);
    }

    bool CreateUncompensatedReference(UnityIl2CppBridge& il, Target& target, void* source) {
        if (!source || !setPosition) return false;
        auto* object = allocate(gameObjectClass);
        void* name[]{il.stringNew("GakuStage Suitcase Reference")};
        if (!object || !name[0] || !il.InvokeSetter(create, object, name)) return false;
        auto* transform = il.Invoke(goTransform, object);
        bool preserveWorld = false;
        void* parent[]{source, &preserveWorld};
        if (transform && il.InvokeSetter(parentSet, transform, parent)) {
            target.uncompensatedReference = il.gcNew(transform, false);
            target.referenceSource = il.gcNew(source, false);
            if (target.uncompensatedReference && target.referenceSource) return true;
        }
        Release(il, target.uncompensatedReference);
        Release(il, target.referenceSource);
        void* args[]{object};
        il.Invoke(destroy, nullptr, args);
        return false;
    }

    void RemoveClone(UnityIl2CppBridge& il, Prop& prop) {
        if (auto* root = prop.proxy ? il.gcTarget(prop.proxy) : nullptr) {
            bool active = false;
            void* visibleArgs[]{&active};
            il.InvokeSetter(setActive, root, visibleArgs);
            void* args[]{root};
            il.Invoke(destroy, nullptr, args);
        }
        Release(il, prop.proxy);
        for (auto& target : prop.targets) {
            ReleaseReference(il, target);
            Release(il, target.constraint);
            Release(il, target.hand);
            Release(il, target.propTransform);
            Release(il, target.suitcaseBase);
            Release(il,target.rail); Release(il,target.grip); target.railRatio=1.f;
            target.scaleWritten = false;
            target.sampledClip = SIZE_MAX;
        }
        prop.actorId = 0;
        prop.visible = false;
    }

    bool MatchRenderLayer(UnityIl2CppBridge& il, void* clone, void* camera) {
        if (!rendererType || !camera) return false;
        const auto mask = il.ReadValue<uint32_t>(il.mCameraLayers, camera);
        auto layer = il.ReadValue<int32_t>(il.mGoGetLayer, clone, -1);
        const auto admitted = [mask](int32_t bit) { return bit >= 0 && bit < 32 && (mask & (uint32_t{1} << bit)); };
        bool includeInactive = true;
        void* args[]{il.gcTarget(rendererType), &includeInactive};
        auto* array = il.Invoke(getDescendants, clone, args);
        auto* pin = array ? il.gcNew(array, true) : nullptr;
        if (!pin) return false;
        auto** renderers = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
        bool visible = il.arrayLength(array) != 0;
        for (uintptr_t i = 0, count = il.arrayLength(array); i < count; ++i) {
            auto* owner = renderers[i] ? il.Invoke(il.mComponentGetGo, renderers[i]) : nullptr;
            if (!owner) { visible = false; continue; }
            if (admitted(il.ReadValue<int32_t>(il.mGoGetLayer, owner, -1))) continue;
            void* layerArgs[]{&layer};
            visible &= admitted(layer) && il.InvokeSetter(il.mGoSetLayer, owner, layerArgs);
        }
        il.gcFree(pin);
        return visible;
    }

    bool Clone(UnityIl2CppBridge& il, Prop& prop, int actorId, void* camera) {
        prop.failure = "prop_clone_failed";
        auto* root = allocate(gameObjectClass);
        if (!root || !(prop.proxy = il.gcNew(root, false))) return false;
        void* name[]{il.stringNew("GakuStage Actor Prop")};
        if (!name[0] || !il.InvokeSetter(create, root, name)) {
            Release(il, prop.proxy);
            return false;
        }
        bool inactive = false, worldPositionStays = false;
        void* hide[]{&inactive};
        il.InvokeSetter(setActive, root, hide);
        auto* rootTransform = il.Invoke(goTransform, root);
        void* parent[]{il.gcTarget(anchor), &worldPositionStays};
        if (!parent[0] || !il.InvokeSetter(parentSet, rootTransform, parent)) return false;
        void* cloneArgs[]{il.gcTarget(prop.prefab), rootTransform};
        auto* clone = il.Invoke(instantiate, nullptr, cloneArgs);
        if (!clone) return false;
        if (!MatchRenderLayer(il, clone, camera)) {
            prop.failure = "prop_render_layer_unavailable";
            return false;
        }
        void* rename[]{il.stringNew(prop.branch.c_str())};
        if (!rename[0] || !il.InvokeSetter(nameSet, clone, rename)) return false;
        void* componentArgs[]{il.gcTarget(constraintType)};
        int lateUpdateMode = 1; // ActorAnimationConstraintExecuteType.LateUpdate
        for (auto& target : prop.targets) {
            void* path[]{il.stringNew(target.path.c_str())};
            auto* propTransform = path[0] ? il.Invoke(transformFind, rootTransform, path) : nullptr;
            auto* owner = propTransform ? il.Invoke(il.mComponentGetGo, propTransform) : nullptr;
            auto* constraint = owner ? il.Invoke(getComponent, owner, componentArgs) : nullptr;
            target.constraint = constraint ? il.gcNew(constraint, false) : nullptr;
            target.propTransform = propTransform ? il.gcNew(propTransform, false) : nullptr;
            if (!target.constraint) return false;
            if (manualConstraints || prop.branch=="Root_Hknesuitcase") {
                // This clone is sampled explicitly after its sources are updated.
                // Keep Unity from scheduling a second LateUpdate on the same clone.
                auto* behaviour=il.FindClass("UnityEngine","Behaviour");
                auto* disable=behaviour ? il.classGetMethod(behaviour,"set_enabled",1) : nullptr;
                bool automatic=false;
                void* args[]{&automatic};
                if (!disable || !il.InvokeSetter(disable,constraint,args)) {
                    prop.failure=prop.branch=="Root_Hknesuitcase"?"prop_suitcase_manual_update_failed":
                        "prop_manual_update_failed";
                    return false;
                }
            }
            if (prop.branch=="Root_Hknesuitcase") {
                void* basePath[]{il.stringNew("base1_Hknesuitcase")};
                auto* base = propTransform && basePath[0] ? il.Invoke(transformFind, propTransform, basePath) : nullptr;
                target.suitcaseBase = base && getLocalScale && setLocalScale && getLocalPosition && setLocalPosition &&
                    isChildOf ? il.gcNew(base, false) : nullptr;
                if (target.suitcaseBase) {
                    void* r[]{il.stringNew("base2_Hknesuitcase/Suitcase/handle_1")};
                    void* h[]{il.stringNew("handle_2/handle_3")};
                    auto* rail=il.Invoke(transformFind,base,r);
                    auto* grip=rail?il.Invoke(transformFind,rail,h):nullptr;
                    if (grip) { target.rail=il.gcNew(rail,false); target.grip=il.gcNew(grip,false); }
                }
                if (!target.suitcaseBase) {
                    prop.failure = "prop_suitcase_base_unavailable";
                    return false;
                }
            }
            // The clone has no actor animation job. Use the native constraint's standalone evaluator.
            writeField(constraint, executeType, &lateUpdateMode);
        }
        void* animatorArgs[]{il.gcTarget(animatorType)};
        if (!animatorArgs[0] || !il.Invoke(addComponent, root, animatorArgs)) return false;
        prop.actorId = actorId;
        return true;
    }

    bool SourcesReady(UnityIl2CppBridge& il, const Clip& clip, void* constraint) const {
        if (il.ReadValue<int>(validSourceCount, constraint, -1) == static_cast<int>(clip.bones.size()))
            return true;
        if (readObject && std::all_of(sourceFields.begin(), sourceFields.begin() + clip.bones.size(),
                                     [](void* field) { return field != nullptr; })) {
            // Source references can be valid before the first animation sample sets their weights.
            return std::all_of(sourceFields.begin(), sourceFields.begin() + clip.bones.size(),
                               [&](void* field) { return readObject(field, constraint) != nullptr; });
        }
        return false;
    }

    bool BindNativeSources(UnityIl2CppBridge& il, const Clip& clip, void* actorController, void* constraint) const {
        if (!setupNativeSources || !actorController ||
            !assignable(campusActorClass, getClass(actorController))) return false;
        auto* names = clip.nativeTargets ? il.gcTarget(clip.nativeTargets) : nullptr;
        void* temporary = nullptr;
        if (!names && !clip.adaptScale && stringClass && allocateArray && arraySetValue && nativeTargetsClass) {
            names = allocateArray(stringClass, clip.bones.size());
            temporary = names ? il.gcNew(names, true) : nullptr;
            bool valid = temporary && assignable(nativeTargetsClass, getClass(names));
            for (int i = 0; valid && i < static_cast<int>(clip.bones.size()); ++i) {
                void* args[]{il.stringNew(clip.bones[i].utf8.c_str()), &i};
                valid = args[0] && il.InvokeSetter(arraySetValue, names, args);
            }
            if (!valid) names = nullptr;
        }
        bool ready = names && il.InvokeSetter(clearSources, constraint, nullptr);
        bool adaptScale = clip.adaptScale;
        void* args[]{constraint, names, &adaptScale};
        ready = ready && il.InvokeSetter(setupNativeSources, actorController, args) && SourcesReady(il, clip, constraint);
        if (temporary) il.gcFree(temporary);
        return ready;
    }

    bool SetSources(UnityIl2CppBridge& il, const Clip& clip, void* constraint,
                    const std::array<void*, maxSources>& targets) const {
        if (std::any_of(targets.begin(), targets.begin() + clip.bones.size(), [](void* target) { return !target; }) ||
            !il.InvokeSetter(clearSources, constraint, nullptr)) return false;
        for (size_t i = 0; i < clip.bones.size(); ++i) {
            void* args[]{targets[i]};
            if (!il.InvokeSetter(addSource, constraint, args)) return false;
        }
        // Validate after sampling: the original animation keys the source weights.
        return true;
    }

    bool BindBones(UnityIl2CppBridge& il, const Clip& clip, void* actorRoot, void* actorController, void* constraint,
                   std::array<void*, maxSources>& targets) {
        if (BindNativeSources(il, clip, actorController, constraint) && readObject) {
            bool readable = true;
            for (size_t i = 0; i < clip.bones.size(); ++i) {
                auto* target = sourceFields[i] ? readObject(sourceFields[i], constraint) : nullptr;
                if (target && assignable(transformClass, getClass(target))) targets[i] = target;
                else readable = false;
            }
            if (readable) return true;
            targets.fill(nullptr);
        }
        // Fall through to nativeGetBone / hierarchy lookup even when adaptScale is set
        // so microphones and other scale-adapted props still bind and render.
        if (nativeGetBone && actorController && assignable(nativeActorClass, getClass(actorController))) {
            for (size_t i = 0; i < clip.bones.size(); ++i) {
                void* args[]{il.stringNew(clip.bones[i].utf8.c_str())};
                if (args[0]) targets[i] = il.Invoke(nativeGetBone, actorController, args);
            }
            if (SetSources(il, clip, constraint, targets)) return true;
            targets.fill(nullptr);
        }
        auto* owner = actorRoot ? il.Invoke(il.mComponentGetGo, actorRoot) : nullptr;
        bool inactive = true;
        void* args[]{il.gcTarget(transformType), &inactive};
        auto* array = owner && args[0] ? il.Invoke(getDescendants, owner, args) : nullptr;
        void* pin = array ? il.gcNew(array, true) : nullptr;
        if (!pin) return false;
        std::array<bool, maxSources> ambiguous{};
        auto** children = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
        for (uintptr_t i = 0, count = il.arrayLength(array); i < count; ++i) {
            if (!children[i]) continue;
            auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, children[i]));
            for (size_t index = 0; index < clip.bones.size(); ++index) {
                if (name != clip.bones[index].wide) continue;
                ambiguous[index] |= targets[index] != nullptr;
                targets[index] = children[i];
            }
        }
        void* animatorArgs[]{il.gcTarget(animatorType), &inactive};
        auto* animator = owner && getAnimator ? il.Invoke(getAnimator, owner, animatorArgs) : nullptr;
        for (size_t i = 0; i < clip.bones.size(); ++i) {
            if (targets[i] && !ambiguous[i]) continue;
            targets[i] = nullptr;
            if (clip.bones[i].utf8 == "Reference1_I") targets[i] = actorRoot;
            if (clip.bones[i].utf8 == "LeftHand1_I" && animator && getHumanBone) {
                int leftHand = 17; // UnityEngine.HumanBodyBones.LeftHand
                void* boneArgs[]{&leftHand};
                targets[i] = il.Invoke(getHumanBone, animator, boneArgs);
            }
            if (clip.bones[i].utf8 == "RightHand1_I" && animator && getHumanBone) {
                int rightHand = 18; // UnityEngine.HumanBodyBones.RightHand
                void* boneArgs[]{&rightHand};
                targets[i] = il.Invoke(getHumanBone, animator, boneArgs);
            }
        }
        const bool bound = SetSources(il, clip, constraint, targets);
        il.gcFree(pin);
        return bound;
    }

    bool BindUnitySources(UnityIl2CppBridge& il, void* constraint, const Clip& clip,
                          const std::array<void*, maxSources>& targets) {
        auto* owner = il.Invoke(il.mComponentGetGo, constraint);
        if (!owner) return false;
        for (const auto& api : unityConstraints) {
            if (!api.klass) continue;
            void* componentArgs[]{il.typeGetObject(il.classGetType(api.klass))};
            auto* component = componentArgs[0] ? il.Invoke(getComponent, owner, componentArgs) : nullptr;
            if (!component) continue;
            if (!api.sourceCount || !api.getSource || !api.setSource || !api.addSource) return false;
            const int count = il.ReadValue<int>(api.sourceCount, component, -1);
            if (count < 0) return false;
            for (int index = 0; index < static_cast<int>(clip.bones.size()); ++index) {
                void* indexArgs[]{&index};
                auto source = index < count ? il.ReadValue<UnitySource>(api.getSource, component, {}, indexArgs)
                                            : UnitySource{};
                source.transform = targets[index];
                if (index < count) {
                    void* sourceArgs[]{&index, &source};
                    if (!il.InvokeSetter(api.setSource, component, sourceArgs)) return false;
                } else {
                    void* sourceArgs[]{&source};
                    if (il.ReadValue<int>(api.addSource, component, -1, sourceArgs) != index) return false;
                }
                if (il.ReadValue<UnitySource>(api.getSource, component, {}, indexArgs).transform != targets[index])
                    return false;
            }
        }
        return true;
    }

public:
    void SetManualConstraints(bool enabled) { manualConstraints=enabled; }
    size_t Ready() const { return props.size(); }
    bool SlotReady(size_t slot) const {
        return std::any_of(props.begin(), props.end(), [&](const Prop& prop) {
            return prop.slot == static_cast<int>(slot);
        });
    }
    std::string InspectSlot(UnityIl2CppBridge& il, size_t slot) const {
        using actor_parameter_probe::ReadVector;
        const auto rotation = transformClass ? il.classGetMethod(transformClass, "get_rotation", 0) : nullptr;
        const auto scale = transformClass ? il.classGetMethod(transformClass, "get_lossyScale", 0) : nullptr;
        const auto module = GetModuleHandleW(L"GameAssembly.dll");
        const auto readField = module ? reinterpret_cast<void(*)(void*, void*, void*)>(
            GetProcAddress(module, "il2cpp_field_get_value")) : nullptr;
        const auto object = [&](void* handle) { return handle ? il.gcTarget(handle) : nullptr; };
        const auto vectorField = [&](void* instance, void* field) -> std::string {
            if (!readField || !instance || !field) return "null";
            Vec3 value{};
            readField(instance, field, value.data());
            return '[' + actor_parameter_probe::Number(value[0]) + ',' +
                actor_parameter_probe::Number(value[1]) + ',' + actor_parameter_probe::Number(value[2]) + ']';
        };
        const auto pose = [&](void* node) -> std::string {
            if (!node) return "null";
            return R"({"worldPosition":)" + ReadVector<3>(il, getPosition, node) +
                R"(,"worldRotation":)" + ReadVector<4>(il, rotation, node) +
                R"(,"worldScale":)" + ReadVector<3>(il, scale, node) + '}';
        };
        std::string json = "[";
        for (const auto& prop : props) {
            if (prop.slot != static_cast<int>(slot)) continue;
            auto* root = object(prop.proxy);
            auto* rootTransform = root ? il.Invoke(goTransform, root) : nullptr;
            void* displayArgs[]{prop.displayPath.empty() ? nullptr : il.stringNew(prop.displayPath.c_str())};
            auto* display = rootTransform && displayArgs[0] ? il.Invoke(transformFind, rootTransform, displayArgs) : nullptr;
            for (const auto& target : prop.targets) {
                if (json.size() > 1) json += ',';
                auto* constraint = object(target.constraint);
                json += R"({"branch":)" + ExternalPackages::JsonString(prop.branch) +
                    R"(,"path":)" + ExternalPackages::JsonString(target.path) +
                    R"(,"visible":)" + (prop.visible ? "true" : "false") +
                    R"(,"displayTransform":)" + pose(display) +
                    R"(,"propTransform":)" + pose(object(target.propTransform)) +
                    R"(,"suitcaseBase":)" + pose(object(target.suitcaseBase)) +
                    R"(,"fieldAnchor":)" + pose(object(prop.fieldTarget)) +
                    R"(,"fieldWeights":)" + vectorField(constraint, fieldConstraintWeight) +
                    R"(,"sources":[)";
                if (target.sampledClip < target.clips.size()) {
                    const auto& clip = target.clips[target.sampledClip];
                    for (size_t i = 0; i < clip.bones.size(); ++i) {
                        if (i) json += ',';
                        auto* source = constraint && readObject && sourceFields[i] ?
                            readObject(sourceFields[i], constraint) : nullptr;
                        json += R"({"bone":)" + ExternalPackages::JsonString(clip.bones[i].utf8) +
                            R"(,"pose":)" + pose(source) +
                            R"(,"weights":)" + vectorField(constraint, weightFields[i]) + '}';
                    }
                }
                json += "]}";
            }
        }
        return json + ']';
    }

    // The prop constraint can move its parent after Tick. Recompute only the
    // suitcase skin root from that final parent pose, never resample its clip.
    void FinishSuitcase(UnityIl2CppBridge& il,size_t slot,int actor,const Normalization& n) {
        if (!actor || !transformPoint || !n.nativePivot) return;
        for (auto& prop:props) {
            if (prop.actorId!=actor || prop.slot!=static_cast<int>(slot) || !prop.visible ||
                prop.branch!="Root_Hknesuitcase") continue;
            for (auto& target:prop.targets) {
                if (!target.suitcaseBase || !target.propTransform || target.sampledClip>=target.clips.size()) continue;
                if (!ApplySuitcaseScale(il,target,n))
                    status="prop_suitcase_scale_failed";
            }
        }
    }
    float SuitcaseScale() const { return suitcaseScale; }
    void* Watergun(UnityIl2CppBridge& il) const {
        if (!sampledCount) return nullptr;
        for (const auto& prop:props) if(prop.slot==0 && prop.visible)
            for (const auto& t:prop.targets)
                if(t.path=="Root_Watergun/Prop_Watergun" && t.propTransform && t.sampledClip!=SIZE_MAX)
                    return il.gcTarget(t.propTransform);
        return nullptr;
    }
    unsigned Sampled() const { return sampledCount; }
    unsigned Failed() const { return failedCount + sourceCount - static_cast<unsigned>(props.size()); }
    const char* Status() const { return status; }
    float LeftHandDistance() const { return leftHandDistance; }

    bool SelectDrop(size_t slot, const std::string& choice) {
        if (slot >= dropChoices.size() || !std::any_of(props.begin(), props.end(), [&](const Prop& prop) {
                return prop.slot == static_cast<int>(slot) && prop.choice == choice && !choice.empty();
            })) return false;
        dropChoices[slot] = choice;
        return true;
    }

    std::string DropState(size_t slot) const {
        std::string options = "[";
        for (const auto& prop : props) {
            if (prop.slot != static_cast<int>(slot) || prop.choice.empty()) continue;
            if (options.size() > 1) options += ',';
            options += R"({"id":)" + ExternalPackages::JsonString(prop.choice) +
                       R"(,"label":)" + ExternalPackages::JsonString(prop.label) + "}";
        }
        if (options.size() == 1) return "null";
        return R"({"selected":)" + ExternalPackages::JsonString(dropChoices[slot]) +
               R"(,"options":)" + options + "]}";
    }

    void Reset(UnityIl2CppBridge& il) {
        manualConstraints=false;
        for (auto& prop : props) {
            RemoveClone(il, prop);
            Release(il, prop.prefab);
            Release(il, prop.fieldTarget);
            for (auto& target : prop.targets) {
                for (auto& clip : target.clips) {
                    Release(il, clip.animation);
                    Release(il, clip.nativeTargets);
                }
            }
        }
        props.clear();
        suitcaseScale=1.f;
        dropChoices = {};
        Release(il, anchor);
        Release(il, transformType);
        Release(il, constraintType);
        Release(il, animatorType);
        Release(il, rendererType);
        sampledCount = failedCount = sourceCount = 0;
        leftHandDistance = -1.f;
        status = "unavailable";
    }

    template<typename ResolveFieldTarget>
    void Bind(UnityIl2CppBridge& il, const GakuMotion::jsonlite::Value& profile, void* stageAnchor,
              const std::vector<void*>& dependencies, ResolveFieldTarget resolveFieldTarget) {
        Reset(il);
        const auto* settings = profile.Find("actorProps");
        if (!settings || !settings->IsArray() || !settings->Size() || settings->Size() > 128) return;
        sourceCount = static_cast<unsigned>(settings->Size());
        if (!stageAnchor) return;
        auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
        auto fieldOf = reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(assembly, "il2cpp_class_get_field_from_name"));
        getClass = reinterpret_cast<decltype(getClass)>(GetProcAddress(assembly, "il2cpp_object_get_class"));
        auto read = reinterpret_cast<void*(*)(void*,void*)>(GetProcAddress(assembly, "il2cpp_field_get_value_object"));
        readObject = read;
        allocateArray = reinterpret_cast<decltype(allocateArray)>(GetProcAddress(assembly, "il2cpp_array_new"));
        assignable = reinterpret_cast<decltype(assignable)>(GetProcAddress(assembly, "il2cpp_class_is_assignable_from"));
        allocate = reinterpret_cast<void*(*)(void*)>(GetProcAddress(assembly, "il2cpp_object_new"));
        writeField = reinterpret_cast<void(*)(void*,void*,void*)>(GetProcAddress(assembly, "il2cpp_field_set_value"));
        writeObjectField = reinterpret_cast<decltype(writeObjectField)>(GetProcAddress(assembly, "il2cpp_field_set_value_object"));
        auto* transform = il.FindClass("UnityEngine", "Transform");
        transformClass = transform;
        auto* constraint = il.FindClass("ActorAnimation", "ActorAnimationConstraintTransformBone");
        auto* motion = il.FindClass("VL", "MotionDefine");
        auto* animData = il.FindClass("VL", "AnimationData");
        auto* clipClass = il.FindClass("UnityEngine", "AnimationClip");
        auto* animatorClass = il.FindClass("UnityEngine", "Animator");
        gameObjectClass = il.FindClass("UnityEngine", "GameObject");
        objectClass = il.FindClass("UnityEngine", "Object");
        if (!fieldOf || !read || !getClass || !assignable || !allocate || !writeField || !gameObjectClass ||
            !objectClass || !transform || !constraint || !motion || !animData || !clipClass || !animatorClass) return;
        auto* base = fieldOf(motion, "baseAnimation");
        auto* propDefinitions = fieldOf(motion, "propConstraints");
        auto* clipField = fieldOf(animData, "clip");
        auto* load = il.FindMethodWithParams(il.cAssetBundle, "LoadAsset", 2, "String", "System.Type");
        create = il.FindMethodWithParams(gameObjectClass, ".ctor", 1, "String");
        instantiate = il.FindMethodWithParams(objectClass, "Instantiate", 2, "UnityEngine.Object", "UnityEngine.Transform");
        destroy = il.FindMethodWithParams(objectClass, "Destroy", 1, "UnityEngine.Object");
        nameSet = il.classGetMethod(objectClass, "set_name", 1);
        goTransform = il.classGetMethod(gameObjectClass, "get_transform", 0);
        setActive = il.classGetMethod(gameObjectClass, "SetActive", 1);
        parentSet = il.FindMethodWithParams(transform, "SetParent", 2, "Transform", "Boolean");
        transformFind = il.FindMethodWithParams(transform, "Find", 1, "String");
        getComponent = il.FindMethodWithParams(gameObjectClass, "GetComponent", 1, "System.Type");
        getDescendants = il.FindMethodWithParams(gameObjectClass, "GetComponentsInChildren", 2, "System.Type", "Boolean");
        getAnimator = il.FindMethodWithParams(gameObjectClass, "GetComponentInChildren", 2, "System.Type", "Boolean");
        getHumanBone = il.FindMethodWithParams(animatorClass, "GetBoneTransform", 1, "HumanBodyBones");
        transformPoint=il.FindMethodWithParams(transform,"TransformPoint",1,"Vector3");
        getPosition = il.classGetMethod(transform, "get_position", 0);
        setPosition = il.classGetMethod(transform, "set_position", 1);
        getLocalScale = il.classGetMethod(transform, "get_localScale", 0);
        setLocalScale = il.classGetMethod(transform, "set_localScale", 1);
        getLocalPosition = il.classGetMethod(transform, "get_localPosition", 0);
        setLocalPosition = il.classGetMethod(transform, "set_localPosition", 1);
        isChildOf = il.FindMethodWithParams(transform, "IsChildOf", 1, "Transform");
        const std::array names{"PositionConstraint", "RotationConstraint", "ScaleConstraint"};
        unityConstraints = {};
        for (size_t i = 0; i < names.size(); ++i) {
            auto& api = unityConstraints[i];
            api.klass = il.FindClass("UnityEngine.Animations", names[i]);
            if (!api.klass) continue;
            api.sourceCount = il.classGetMethod(api.klass, "get_sourceCount", 0);
            api.getSource = il.FindMethodWithParams(api.klass, "GetSource", 1, "Int32");
            api.setSource = il.FindMethodWithParams(api.klass, "SetSource", 2, "Int32", "ConstraintSource");
            api.addSource = il.FindMethodWithParams(api.klass, "AddSource", 1, "ConstraintSource");
        }
        sample = il.FindMethodWithParams(clipClass, "SampleAnimation", 2, "GameObject", "Single");
        lateUpdate = il.classGetMethod(constraint, "LateUpdate", 0);
        addComponent = il.FindMethodWithParams(gameObjectClass, "AddComponent", 1, "System.Type");
        clearSources = il.classGetMethod(constraint, "ClearSource", 0);
        addSource = il.FindMethodWithParams(constraint, "AddSource", 1, "UnityEngine.Transform");
        validSourceCount = il.classGetMethod(constraint, "GetValidSourceCount", 0);
        nativeActorClass = il.FindClass("VL.Core", "VLActorController");
        nativeGetBone = il.FindMethodWithParams(nativeActorClass, "GetBoneTransformByName", 1, "String");
        campusActorClass = il.FindClass("Campus.Common", "CampusActorController");
        setupNativeSources = il.FindMethodWithParams(campusActorClass, "SetupPropConstraintSource", 3,
                                                    "ActorAnimationConstraintTransformBone");
        auto classFromType = reinterpret_cast<void*(*)(void*)>(GetProcAddress(assembly, "il2cpp_class_from_type"));
        auto typeKind = reinterpret_cast<int(*)(void*)>(GetProcAddress(assembly, "il2cpp_type_get_type"));
        nativeTargetsClass = setupNativeSources && classFromType && il.methodGetParam
            ? classFromType(il.methodGetParam(setupNativeSources, 1)) : nullptr;
        stringClass = il.FindClass("System", "String");
        arraySetValue = il.FindMethodWithParams(il.FindClass("System", "Array"), "SetValue", 2, "System.Object", "Int32");
        for (size_t i = 0; i < sourceFields.size(); ++i) {
            const auto name = "constraintSource" + std::to_string(i);
            sourceFields[i] = fieldOf(constraint, name.c_str());
            const auto weight = "constraintWeight" + std::to_string(i);
            weightFields[i] = fieldOf(constraint, weight.c_str());
        }
        if (!base || !clipField || !load || !create || !instantiate || !destroy || !nameSet || !goTransform ||
            !setActive || !parentSet || !transformFind || !getComponent || !getDescendants || !sample || !lateUpdate) return;
        executeType = fieldOf(constraint, "executeType");
        fieldConstraintSource = fieldOf(constraint, "fieldConstraintSource0");
        fieldConstraintWeight = fieldOf(constraint, "fieldConstraintWeight0");
        if (!executeType || !addComponent || !clearSources || !addSource || !validSourceCount) return;
        const auto type = [&](void* klass) { return il.typeGetObject(il.classGetType(klass)); };
        if (auto* t = type(transform)) transformType = il.gcNew(t, false);
        if (auto* t = type(constraint)) constraintType = il.gcNew(t, false);
        if (auto* t = type(animatorClass)) animatorType = il.gcNew(t, false);
        if (auto* t = type(il.cRenderer)) rendererType = il.gcNew(t, false);
        anchor = il.gcNew(stageAnchor, false);
        if (!anchor || !transformType || !constraintType || !animatorType || !rendererType) return;

        const auto asset = [&](const std::string& bundleName, const std::string& assetName, void* klass) -> void* {
            if (bundleName.empty() || assetName.empty()) return nullptr;
            const std::wstring wanted(bundleName.begin(), bundleName.end());
            for (auto* handle : dependencies) {
                auto* bundle = il.gcTarget(handle);
                if (!bundle || LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, bundle)) != wanted)
                    continue;
                void* args[]{il.stringNew(assetName.c_str()), type(klass)};
                auto* value = args[0] && args[1] ? il.Invoke(load, bundle, args) : nullptr;
                return value && assignable(klass, getClass(value)) ? value : nullptr;
            }
            return nullptr;
        };
        // Some motion groups export several MotionDefine objects under a
        // single container key. The original AnimationClip names distinguish
        // the branches. Resolve them without adding synthetic container keys.
        const auto animationOf = [&](void* definition) -> void* {
            auto* data = definition ? read(base, definition) : nullptr;
            auto* animation = data && getClass(data) == animData ? read(clipField, data) : nullptr;
            return animation && assignable(clipClass, getClass(animation)) ? animation : nullptr;
        };
        const auto groupMotion = [&](const std::string& bundleName, const std::string& animationName) -> void* {
            if (bundleName.empty() || animationName.empty()) return nullptr;
            auto* all = il.FindMethodWithParams(il.cAssetBundle, "LoadAllAssets", 1, "System.Type");
            void* args[]{type(motion)};
            if (!all || !args[0]) return nullptr;
            const std::wstring wanted(bundleName.begin(), bundleName.end());
            const std::wstring clipName(animationName.begin(), animationName.end());
            for (auto* handle : dependencies) {
                auto* bundle = il.gcTarget(handle);
                if (!bundle || LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, bundle)) != wanted)
                    continue;
                auto* array = il.Invoke(all, bundle, args);
                auto* pin = array ? il.gcNew(array, true) : nullptr;
                if (!pin) return nullptr;
                void* found = nullptr;
                auto** items = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
                for (uintptr_t i = 0, count = il.arrayLength(array); i < count; ++i) {
                    auto* item = items[i];
                    if (!item || !assignable(motion, getClass(item))) continue;
                    auto* clip = animationOf(item);
                    if (!clip || LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, clip)) != clipName)
                        continue;
                    if (found && found != item) { found = nullptr; break; }
                    found = item;
                }
                il.gcFree(pin);
                return found;
            }
            return nullptr;
        };
        const auto authoredTargets = [&](void* definition, const std::string& wanted) -> void* {
            if (!definition || !propDefinitions || !nativeTargetsClass || !typeKind) return nullptr;
            auto* collection = read(propDefinitions, definition);
            auto* klass = collection ? getClass(collection) : nullptr;
            if (!klass) return nullptr;
            const bool array = typeKind(il.classGetType(klass)) == 0x1d;
            auto* item = array ? il.FindMethodWithParams(il.FindClass("System", "Array"), "GetValue", 1, "Int32")
                               : il.FindMethodWithParams(klass, "get_Item", 1, "Int32");
            const size_t count = array ? il.arrayLength(collection) :
                static_cast<size_t>(std::clamp(il.ReadValue<int>(il.classGetMethod(klass, "get_Count", 0), collection), 0, 128));
            if (!item || count > 128) return nullptr;
            auto* pin = il.gcNew(collection, true);
            if (!pin) return nullptr;
            void* result = nullptr;
            for (int i = 0; i < static_cast<int>(count); ++i) {
                void* args[]{&i};
                auto* row = il.Invoke(item, collection, args);
                auto* rowClass = row ? getClass(row) : nullptr;
                auto* nameField = rowClass ? fieldOf(rowClass, "prop") : nullptr;
                auto* targetsField = rowClass ? fieldOf(rowClass, "constraintTargets") : nullptr;
                if (!nameField || !targetsField ||
                    LiveBundleMountRunner::ReadString(read(nameField, row)) != std::wstring(wanted.begin(), wanted.end()))
                    continue;
                auto* targets = read(targetsField, row);
                if (targets && assignable(nativeTargetsClass, getClass(targets))) result = il.gcNew(targets, false);
                break;
            }
            il.gcFree(pin);
            return result;
        };

        for (const auto& row : settings->arrayItems) {
            const auto* clips = row.Find("clips");
            const int slot = row.IntPath("slot", -1);
            if (slot < 0 || slot >= static_cast<int>(nativeActorSlots) || !clips || !clips->IsArray() || !clips->Size() || clips->Size() > 512)
                continue;
            Prop prop;
            prop.slot = slot;
            prop.choice = row.StringPath("dropChoice", "");
            prop.label = row.StringPath("dropLabel", "");
            prop.displayPath = row.StringPath("displayPath", "");
            auto* prefab = asset(row.StringPath("prefabBundle", ""), row.StringPath("prefab", ""), gameObjectClass);
            if (!prefab || !(prop.prefab = il.gcNew(prefab, false))) continue;
            const auto* fieldPath = row.Find("fieldTargetPath");
            if (fieldPath && writeObjectField && fieldConstraintSource && readObject) {
                if (auto* transform = resolveFieldTarget(*fieldPath))
                    prop.fieldTarget = il.gcNew(transform, false);
            }
            size_t loadedClips = 0;
            for (const auto& rowClip : clips->arrayItems) {
                const auto* config = rowClip.Find("constraint");
                const auto* bones = config ? config->Find("constraintTargets") : nullptr;
                const int adaptScale = config ? config->IntPath("isAdaptScale", -1) : -1;
                const int field = config ? config->IntPath("isFieldConstraint", -1) : -1;
                const int execution = config ? config->IntPath("executeType", -1) : -1;
                if (!bones || !bones->IsArray() || !bones->Size() || bones->Size() > maxSources ||
                    (field != 0 && field != 1) || (adaptScale != 0 && adaptScale != 1) ||
                    (field == 1) != (prop.fieldTarget != nullptr) ||
                    (execution != 0 && !(field == 1 && execution == 2))) break;
                const auto path = rowClip.StringPath("path", "");
                const auto branch = rowClip.StringPath("branch", "");
                if (branch.empty() || !path.starts_with(branch + "/") ||
                    (!prop.branch.empty() && branch != prop.branch)) break;
                auto targetIt = std::find_if(prop.targets.begin(), prop.targets.end(),
                                             [&](const Target& item) { return item.path == path; });
                const double start = rowClip.FloatPath("start", -1);
                const double duration = rowClip.FloatPath("duration", -1);
                const double clipIn = rowClip.FloatPath("clipIn", -1);
                const double speed = rowClip.FloatPath("timeScale", -1);
                if (!std::isfinite(start + duration + clipIn + speed) || start < 0 ||
                    duration <= 0 || clipIn < 0 || speed <= 0 ||
                    (targetIt != prop.targets.end() && !targetIt->clips.empty() &&
                     start < targetIt->clips.back().end - 0.0001)) break;
                const auto motionBundle = rowClip.StringPath("motionBundle", "");
                const auto motionAsset = rowClip.StringPath("motionAsset", "");
                const auto clipName = rowClip.StringPath("animation", "");
                auto* definition = motionAsset != motionBundle && motionAsset == clipName
                    ? groupMotion(motionBundle, clipName) : asset(motionBundle, motionAsset, motion);
                auto* animation = animationOf(definition);
                if (!animation) break;
                auto* kept = il.gcNew(animation, false);
                if (!kept) break;
                Clip clip{start, start + duration, clipIn, speed, kept,
                          authoredTargets(definition, config->StringPath("prop", "")), adaptScale == 1, {}, {}, {}, {}};
                for (const auto& bone : bones->arrayItems) {
                    const auto name = bone.AsString("");
                    clip.bones.push_back({name, std::wstring(name.begin(), name.end())});
                }
                if (const auto* weights = rowClip.Find("fieldSourceWeights"); prop.fieldTarget &&
                    fieldConstraintWeight && weights && weights->IsArray() && weights->Size() == 1) {
                    const auto* values = weights->At(0);
                    if (values && values->IsArray() && values->Size() == 3) {
                        Vec3 weight{};
                        for (size_t i = 0; i < weight.size(); ++i)
                            weight[i] = static_cast<float>(values->At(i)->AsDouble(NAN));
                        if (std::all_of(weight.begin(), weight.end(), [](float v) { return std::isfinite(v); }))
                            clip.fieldWeights = weight;
                    }
                }
                if (const auto* curves = rowClip.Find("weightCurves"); prop.fieldTarget && fieldConstraintWeight &&
                    curves && curves->IsArray() && curves->Size() == 1 + clip.bones.size()) {
                    for (const auto& vector : curves->arrayItems) {
                        std::array<AuthoredScalarCurve, 3> channels;
                        if (!vector.IsArray() || vector.Size() != channels.size()) break;
                        bool valid = true;
                        for (size_t axis = 0; axis < channels.size(); ++axis) valid &= channels[axis].Load(vector.At(axis));
                        if (!valid) break;
                        clip.weightCurves.push_back(std::move(channels));
                    }
                    if (clip.weightCurves.size() != curves->Size()) clip.weightCurves.clear();
                }
                if (const auto* weights = rowClip.Find("sourceWeights"); weights &&
                    weights->IsArray() && weights->Size() == clip.bones.size()) {
                    for (const auto& row : weights->arrayItems) {
                        if (!row.IsArray() || row.Size() != 3) break;
                        Vec3 weight{};
                        for (size_t i = 0; i < weight.size(); ++i)
                            weight[i] = static_cast<float>(row.At(i)->AsDouble(NAN));
                        if (!std::all_of(weight.begin(), weight.end(), [](float v) { return std::isfinite(v); })) break;
                        clip.authoredWeights.push_back(weight);
                    }
                    if (clip.authoredWeights.size() != clip.bones.size()) clip.authoredWeights.clear();
                }
                prop.branch = branch;
                if (targetIt == prop.targets.end()) {
                    prop.targets.push_back(Target{path, {}});
                    targetIt = std::prev(prop.targets.end());
                }
                targetIt->clips.push_back(std::move(clip));
                ++loadedClips;
            }
            if (loadedClips == clips->Size() && !prop.targets.empty()) {
                if (!prop.choice.empty() && dropChoices[slot].empty()) dropChoices[slot] = prop.choice;
                props.push_back(std::move(prop));
            }
            else {
                Release(il, prop.prefab);
                Release(il, prop.fieldTarget);
                for (auto& target : prop.targets) {
                    for (auto& clip : target.clips) {
                        Release(il, clip.animation);
                        Release(il, clip.nativeTargets);
                    }
                }
            }
        }
    }

    template<typename FindActor>
    void Tick(UnityIl2CppBridge& il, void* camera, const std::array<int, nativeActorSlots>& cast, double seconds,
              const std::array<Normalization, nativeActorSlots>& normalizations, FindActor findActor) {
        suitcaseScale = 1.f;
        sampledCount = failedCount = 0;
        leftHandDistance = -1.f;
        status = props.empty() ? "unavailable" : "no_actor_selected";
        for (auto& prop : props) {
            if (!prop.choice.empty() && prop.choice != dropChoices[prop.slot]) {
                if (prop.proxy) RemoveClone(il, prop);
                continue;
            }
            const int id = cast[prop.slot];
            const auto [actorRoot, actorController] = findActor(id);
            if (!actorRoot || (prop.actorId && prop.actorId != id)) RemoveClone(il, prop);
            if (id != prop.failedActor) {
                prop.failedActor = 0;
                prop.failedClip = SIZE_MAX;
            }
            if (id && !actorRoot) { status = "actor_root_unavailable"; ++failedCount; continue; }
            if (!actorRoot) continue;
            size_t firstActive = SIZE_MAX;
            for (size_t ti = 0; ti < prop.targets.size(); ++ti) {
                auto& t = prop.targets[ti];
                t.activeClip=SIZE_MAX;
                t.boundNow=false;
                const auto clip = std::find_if(t.clips.rbegin(), t.clips.rend(), [&](const Clip& item) {
                    return seconds >= item.start - 0.00001 && seconds < item.end;
                });
                if (clip != t.clips.rend()) {
                    t.activeClip = static_cast<size_t>(std::distance(clip, t.clips.rend()) - 1);
                    if (firstActive == SIZE_MAX) firstActive = t.activeClip;
                }
            }
            if (firstActive == SIZE_MAX) {
                status = "outside_prop_clip";
                if (auto* root = prop.proxy ? il.gcTarget(prop.proxy) : nullptr; root && prop.visible) {
                    bool active = false;
                    void* args[]{&active};
                    il.InvokeSetter(setActive, root, args);
                    prop.visible = false;
                }
                continue;
            }
            if (prop.failedActor == id && prop.failedClip == firstActive) {
                status = prop.failure;
                ++failedCount;
                continue;
            }
            const auto fail = [&](const char* reason) {
                RemoveClone(il, prop);
                prop.failedActor = id;
                prop.failedClip = firstActive;
                status = prop.failure = reason;
                ++failedCount;
            };
            if (!prop.proxy && !Clone(il, prop, id, camera)) { fail(prop.failure); continue; }
            auto* root = il.gcTarget(prop.proxy);
            if (!root) { fail("prop_instance_unavailable"); continue; }
            if (!prop.visible) {
                bool active = true;
                void* activeArgs[]{&active};
                if (!il.InvokeSetter(setActive, root, activeArgs)) { fail("prop_activation_failed"); continue; }
                prop.visible = true;
            }
            bool ok = true;
            for (size_t ti = 0; ti < prop.targets.size(); ++ti) {
                if (prop.targets[ti].activeClip == SIZE_MAX) continue;
                auto& target = prop.targets[ti];
                const auto& clip = target.clips[target.activeClip];
                auto* constraint = target.constraint ? il.gcTarget(target.constraint) : nullptr;
                if (!constraint) { fail("prop_instance_unavailable"); ok = false; break; }
                // The suitcase clip animates base1 rotation, never its translation or scale.
                // Retain those two channels until the final native pose is available.
                if ((!normalizations[prop.slot].nativePivot || !transformPoint) && !RestoreSuitcaseScale(il, target)) {
                    fail("prop_suitcase_scale_restore_failed");
                    ok = false;
                    break;
                }
                const bool binding = target.activeClip != target.sampledClip;
                target.boundNow = binding;
                if (binding) {
                    std::array<void*, maxSources> targets{};
                    if (!BindBones(il, clip, actorRoot, actorController, constraint, targets)) {
                        fail(clip.adaptScale ? "prop_native_scale_binding_failed" : "prop_bone_binding_failed");
                        ok = false;
                        break;
                    }
                    ReleaseReference(il, target);
                    // Keep the original reference orientation and scale, while removing the
                    // Stage-only root shift used to hold the actor's Hips in X/Z.
                    if (prop.branch == "Root_Hknesuitcase" && clip.bones.size() == 1 &&
                        clip.bones.front().utf8 == "Reference1_I") {
                        if (!CreateUncompensatedReference(il, target, targets.front())) {
                            fail("prop_reference_creation_failed");
                            ok = false;
                            break;
                        }
                        targets.front() = il.gcTarget(target.uncompensatedReference);
                        if (!SetSources(il, clip, constraint, targets)) {
                            fail("prop_reference_binding_failed");
                            ok = false;
                            break;
                        }
                    }
                    if (!BindUnitySources(il, constraint, clip, targets)) {
                        fail("prop_unity_constraint_binding_failed");
                        ok = false;
                        break;
                    }
                    if (prop.fieldTarget) {
                        auto* field = il.gcTarget(prop.fieldTarget);
                        if (!field) { fail("prop_field_anchor_unavailable"); ok = false; break; }
                        writeObjectField(constraint, fieldConstraintSource, field);
                        if (readObject(fieldConstraintSource, constraint) != field) {
                            fail("prop_field_anchor_rejected");
                            ok = false;
                            break;
                        }
                    }
                    Release(il, target.hand);
                    for (size_t i = 0; i < clip.bones.size(); ++i)
                        if (clip.bones[i].utf8 == "LeftHand1_I") target.hand = il.gcNew(targets[i], false);
                }
            }
            if (!ok) continue;
            void* lastAnim = nullptr;
            float lastTime = NAN;
            for (size_t ti = 0; ti < prop.targets.size(); ++ti) {
                if (prop.targets[ti].activeClip == SIZE_MAX) continue;
                const auto& clip = prop.targets[ti].clips[prop.targets[ti].activeClip];
                auto* anim = il.gcTarget(clip.animation);
                float time = static_cast<float>(std::max(0.0, seconds - clip.start) * clip.speed + clip.clipIn);
                if (anim == lastAnim && time == lastTime) continue;
                void* args[]{root, &time};
                if (!il.InvokeSetter(sample, anim, args)) { fail("prop_animation_sample_failed"); ok = false; break; }
                lastAnim = anim;
                lastTime = time;
            }
            if (!ok) continue;
            for (size_t ti = 0; ti < prop.targets.size(); ++ti) {
                if (prop.targets[ti].activeClip == SIZE_MAX) continue;
                auto& target = prop.targets[ti];
                const auto& clip = target.clips[target.activeClip];
                auto* constraint = il.gcTarget(target.constraint);
                float time = static_cast<float>(std::max(0.0, seconds - clip.start) * clip.speed + clip.clipIn);
                // The phone prefab starts with zero weights. The compiled character clips
                // bind these constants through the native actor, which the standalone clone lacks.
                if (!clip.authoredWeights.empty()) {
                    bool fieldsReady = true;
                    for (size_t i = 0; i < clip.authoredWeights.size(); ++i) {
                        if (!weightFields[i]) { fieldsReady = false; break; }
                        auto weights = clip.authoredWeights[i];
                        writeField(constraint, weightFields[i], weights.data());
                    }
                    if (!fieldsReady) { fail("prop_weight_fields_unavailable"); ok = false; break; }
                }
                if (clip.fieldWeights) {
                    auto weights = *clip.fieldWeights;
                    writeField(constraint, fieldConstraintWeight, weights.data());
                }
                if (!clip.weightCurves.empty()) {
                    bool ready = true;
                    for (size_t i = 0; i < clip.weightCurves.size(); ++i) {
                        auto* field = i == clip.bones.size() ? fieldConstraintWeight : weightFields[i];
                        if (!field) { ready = false; break; }
                        Vec3 weight{};
                        for (size_t axis = 0; axis < weight.size(); ++axis) weight[axis] = clip.weightCurves[i][axis].Sample(time);
                        if (!std::all_of(weight.begin(), weight.end(), [](float value) { return std::isfinite(value); })) {
                            ready = false;
                            break;
                        }
                        writeField(constraint, field, weight.data());
                    }
                    if (!ready) { fail("prop_field_weight_curve_unavailable"); ok = false; break; }
                }
                if (target.boundNow && !SourcesReady(il, clip, constraint)) {
                    fail("prop_constraint_sources_rejected");
                    ok = false;
                    break;
                }
                if (target.uncompensatedReference) {
                    auto* reference = il.gcTarget(target.uncompensatedReference);
                    auto* source = il.gcTarget(target.referenceSource);
                    auto position = il.ReadValue<Vec3>(getPosition, source, {NAN, NAN, NAN});
                    const auto& normalization = normalizations[prop.slot];
                    void* parentArgs[]{normalization.scaledBone};
                    const bool inheritsScale = source && normalization.scaledBone &&
                        (source == normalization.scaledBone || il.ReadValue<bool>(isChildOf, source, false, parentArgs));
                    const float inverseScale = inheritsScale ? 1.f / normalization.factor : 1.f;
                    // Evaluate the native prop constraint in authored coordinates.
                    // Its result is normalized once, around the actor pivot, below.
                    Vec3 sourceScale{inverseScale, inverseScale, inverseScale};
                    void* scaleArgs[]{sourceScale.data()};
                    if (!reference || !il.InvokeSetter(setLocalScale, reference, scaleArgs)) {
                        fail("prop_reference_scale_failed");
                        ok = false;
                        break;
                    }
                    position=AuthoredSource(position,normalization,inheritsScale);
                    void* args[]{position.data()};
                    if (!source || !reference ||
                        !std::all_of(position.begin(), position.end(), [](float value) { return std::isfinite(value); }) ||
                        !il.InvokeSetter(setPosition, reference, args)) {
                        fail("prop_reference_position_failed");
                        ok = false;
                        break;
                    }
                }
                if (!il.InvokeSetter(lateUpdate, constraint, nullptr)) { fail("prop_constraint_update_failed"); ok = false; break; }
                if (target.hand && target.propTransform) {
                    const auto hand = il.ReadValue<Vec3>(getPosition, il.gcTarget(target.hand), {NAN, NAN, NAN});
                    const auto item = il.ReadValue<Vec3>(getPosition, il.gcTarget(target.propTransform), {NAN, NAN, NAN});
                    const auto distance = std::hypot(hand[0] - item[0], hand[1] - item[1], hand[2] - item[2]);
                    if (std::isfinite(distance)) leftHandDistance = distance;
                }
                if (target.suitcaseBase && !ApplySuitcaseScale(il, target, normalizations[prop.slot])) {
                    fail("prop_suitcase_scale_failed");
                    ok = false;
                    break;
                }
                target.sampledClip = target.activeClip;
            }
            if (!ok) continue;
            prop.failedActor = 0;
            prop.failedClip = SIZE_MAX;
            status = "prop_sampled";
            ++sampledCount;
        }
    }
};
}

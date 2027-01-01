#pragma once
#include "StageStall.hpp"
#include "NativeActorProps.hpp"
#include "StageLiveWind.hpp"
#include "ActorMovementRoot.hpp"
#include "NativeActorRigMotions.hpp"
#include "NativeActorMotionVariants.hpp"
#include "StageHeadHold.hpp"
#include "StageFaceOwnership.hpp"
#include "StageSceneDriver.hpp"
#include "StageVocalCamera.hpp"
#include "StagePortraitFocus.hpp"
#include "AuthoredActorFocus.hpp"
#include "StagePupilControl.hpp"
#include "StageMonitorLinks.hpp"
#include "StageWaterEffects.hpp"
#include "StageActorParameters.hpp"
#include "StageVirtualActorEffect.hpp"
#include "StageSweatParticles.hpp"
#include "StageSwingProbe.hpp"
#include "StageFirstEvaluation.hpp"
#include "StagePhotographyPlayback.hpp"
#include "EngineLiveTransport.hpp"
#include "RoarTimeline.hpp"
#include "LiveWarmup.hpp"
#include "NativeLiveBinder.hpp"
#include "StageVirtualCast.hpp"
#include "StagePhotographySettling.hpp"
#include "StageSwingTime.hpp"
#include "UnityStageRuntime.hpp"
#include "ActorLayout.hpp"
#include "HifActorTimeline.hpp"
#include "ActorProportion.hpp"
#include "EndlessDanceRailLegs.hpp"
#include "NativeFocusVolume.hpp"
#include "NativeBackgroundCanvas.hpp"
#include "NativeTitanOverlay.hpp"
#include "StageSubtitleOverlay.hpp"
#include "StageCasterAudit.hpp"
#include "StageActorLightLookAt.hpp"
#include "StageHeadLightConstraint.hpp"
#include "StageCameraSpotlights.hpp"
#include "StageOutputCamera.hpp"
#include "StageLensProjection.hpp"
#include "StageLetterbox.hpp"
#include "StagePresentationFit.hpp"
#include "NativeDirectionalLighting.hpp"
#include "StagePhotographyScene.hpp"
#include "../include/GkJsonLite.hpp"
#include <atomic>
#include <chrono>
#include <optional>

namespace GakuStage {
class NativePerformance {
    friend struct EngineProportionTest;
    friend struct SuitcaseTest;
    friend struct CameraFineTest;
    friend struct PhotographyLayoutTest;
    friend struct HiddenActorShadowTest;
    GakuLogService actorReturnLog{};
    ULONGLONG nextWakeTrace{};
    using Vec = std::array<float, 3>;
    using Quat = std::array<float, 4>;
    struct Actor { int id; std::wstring label; void* player; void* root; void* head; void* controller; void* animation; bool actorsAdded; unsigned eyeBoneMask; std::array<void*, 2> eyes; void* rightHand; void* leftHand; float humanScale; void* seatPelvis; std::string character; void* movementRoot{}; int controllerId{}; float modelScaleBase{}; };
    external::LiveWind liveWind;
    unsigned lastWindRoute{~0u};
    uint64_t lastWindSources{};
    std::array<int,nativeActorSlots> lastWindCast{};
    bool endlessDancePlacement{};
    bool unit005ActorIk{};
    std::array<void*, nativeActorSlots> stageIkControllers{};
    void *setupStageIk{}, *resetStageIk{};
    ActorProportion actorProportion{};
    std::array<float, 3> unitProportionScales{};
    std::string proportionReferenceCharacter;
    bool proportionAllSlots{};
    ActorSlotSwitches actorProportionEnabled = allActorSlotsEnabled;
    // Actors owns the model's static calibration. Stage owns only the body
    // factor above Hips, including any manual adjustment for this binding.
    void* externalScaleContext{};
    float (*externalScaleReader)(void*, int){};
    struct ModelScale {
        int actor{}, controller{};
        float base{};
        float Minimum() const { return std::max(25.f, 25.f * base); }
        float Maximum() const { return std::min(400.f, 400.f * base); }
    };
    struct ManualScale {
        int actor{}, controller{};
        float percent{};
        bool Matches(const ModelScale& model) const {
            return actor == model.actor && controller == model.controller && percent > 0.f;
        }
    };
    std::array<ManualScale, nativeActorSlots> manualScale{};
    bool nativeCameraHeightEnabled = true;
    void *getBoneLocalScale{}, *getBoneWorldScale{}, *setBoneLocalScale{}, *proportionGetParent{};
    struct RailLegRotation { void* bone{}; Quat original{}, applied{}; };
    std::array<RailLegRotation, 6> railLegRotations{};
    void *railGetLocalRotation{}, *railSetLocalRotation{}, *railSetWorldRotation{};
    struct HiddenActorRenderer {
        int actor;
        void *handle, *setter;
        bool original;
        void *getShadow, *setShadow;
        int originalShadow{-1};
        bool disabledByStage{};

        void DisableRenderer(UnityIl2CppBridge& il, void* renderer) {
            // The custom actor pass can draw enabled renderers independently of
            // the ordinary shadow caster. Keep the hierarchy and Animator alive.
            if (!original && il.mRendererSetEnabled && il.ReadBool(il.mRendererGetEnabled, renderer)) {
                bool off = false;
                void* args[]{&off};
                if (il.InvokeSetter(il.mRendererSetEnabled, renderer, args)) disabledByStage = true;
            }
        }

        void SuppressShadow(UnityIl2CppBridge& il, void* renderer) {
            if (!getShadow || !setShadow) return;
            const int mode = il.ReadValue<int>(getShadow, renderer, -1);
            if (mode < 0 || mode > 3) return;
            if (originalShadow < 0) originalShadow = mode;
            if (mode != 0) {
                int off = 0;
                void* args[]{&off};
                il.InvokeSetter(setShadow, renderer, args);
            }
        }
        void RestoreShadow(UnityIl2CppBridge& il, void* renderer) const {
            if (originalShadow <= 0 || il.ReadValue<int>(getShadow, renderer, -1) != 0) return;
            int mode = originalShadow;
            void* args[]{&mode};
            il.InvokeSetter(setShadow, renderer, args);
        }
    };
    std::vector<HiddenActorRenderer> hiddenActorRenderers;
    struct HiddenShadowGroup { int actor; void *handle, *setter; };
    std::vector<HiddenShadowGroup> hiddenShadowGroups;
    size_t hiddenCasterLeaks{};
    using SleepingActor = StagePhotographyPlayback::HiddenClock;
    std::vector<SleepingActor> sleepingActors;
    std::vector<void*> actorOcclusionOverrides;
    std::array<int, nativeActorSlots> actorOcclusionCast{};
    ULONGLONG nextActorOcclusionScan{};
    void* actorOcclusionSetter{};
    void* rendererCachedPointerField{};
    void (*readRendererField)(void*, void*, void*){};
    bool (*readNativeDynamicOcclusion)(void*){};
    unsigned actorOcclusionRestoreFailures{};
    std::array<int, 3> visibilityCast{};
    ULONGLONG nextActorVisibilityScan{};
    enum class FocusAnchor { Stage, Head, Eyes, FocusedEye, RightHand, LeftHand };
    struct Shot {
        double start, end;
        float fov, focalLength;
        void* transform;
        void* lensComponent;
        void* focusTarget;
        float focusOffset;
        int focusSlot;
        FocusAnchor focusAnchor;
        void* focusReference;
        bool relativeFocus, portraitMarker;
        bool virtualActorFocus;
        AuthoredScalarCurve focalCurve{};
        std::array<AuthoredScalarCurve, 7> poseCurves{};
        double focalClipIn{}, focalSpeed{1.};
        Vec actorFocusWorldOffset{};
        void *focusConstraint{}, *focusConstraintSource{};
    };
    using CameraRenderFn = void (*)(void*, void*, void*);
    inline static std::atomic<NativePerformance*> renderOwner{};
    inline static CameraRenderFn originalCameraRender{};
    using CanvasFn = void (*)(void*);
    inline static CanvasFn originalCanvasUpdate{};
    void* canvasUpdateTarget{};
    GakuHookService cameraHooks{};
    void* cameraRenderTarget{};
    struct CameraPose { Vec position; Quat rotation; float fov; };
    Shot venueCameraMotion{};
    bool venueCameraMotionReady{};
    std::vector<Actor> actors;
    void *actorBoundsChildren{}, *actorBoundsType{}, *actorBoundsMask{}, *actorBoundsEnabled{};
    std::vector<Shot> shots;
    std::array<Shot, 4> hifCameras{};
    bool hifCameraReady{};
    std::array<void*, nativeActorSlots> tracks{};
    // Inspect the live track after each cast/variant rebuild, including
    // downloaded stages. No song ID or precomputed list grants eligibility.
    struct DirectorTrack {
        void *binding{}, *muted{};
        std::vector<external::StageWindClock::Span> spans;
        void Inspect(UnityIl2CppBridge& il,void* track){
            *this={};
            auto& r=StageActorRuntime::GraphReflection();
            auto* base=il.FindClass("UnityEngine.Timeline","TrackAsset");
            auto* clipType=il.FindClass("UnityEngine.Timeline","TimelineClip");
            auto* director=il.FindClass("UnityEngine.Playables","PlayableDirector");
            if(!track || !r.objectClass || !base || !clipType || !director || !il.arrayLength ||
               r.objectClass(track)!=il.FindClass("VL.Animation.Timeline","MotionDefinePlayerTimelineTrack")) return;
            auto* get=il.classGetMethod(base,"get_clips",0);
            auto* module=GetModuleHandleW(L"GameAssembly.dll");
            auto returns=module?reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_method_get_return_type")):nullptr;
            if(!get || !returns || !r.typeCode || !returns(get) || r.typeCode(returns(get))!=0x1d) return;
            auto* clips=il.Invoke(get,track);
            const auto count=clips?il.arrayLength(clips):0;
            if(!count || count>4096) return;
            auto* pin=il.gcNew(clips,true);
            if(!pin) return;
            auto* array=static_cast<char*>(il.gcTarget(pin));
            for(size_t i=0;array && i<count;++i){
                auto* clip=reinterpret_cast<void**>(array+32)[i];
                if(!clip || r.objectClass(clip)!=clipType) continue;
                auto* asset=il.Invoke(il.classGetMethod(clipType,"get_asset",0),clip);
                if(!asset || r.objectClass(asset)!=il.FindClass("VL.Animation.Timeline","MotionDefinePlayerTimelineAsset") ||
                   !r.fieldType || !r.readField || !r.Object(asset,"motion")) continue;
                const double start=il.ReadValue<double>(il.classGetMethod(clipType,"get_start",0),clip,NAN);
                const double end=start+il.ReadValue<double>(il.classGetMethod(clipType,"get_duration",0),clip,NAN);
                if(std::isfinite(start) && std::isfinite(end) && start<end) spans.push_back({start,end});
            }
            if(!spans.empty()){
                muted=il.classGetMethod(base,"get_mutedInHierarchy",0);
                binding=il.classGetMethod(director,"GetGenericBinding",1);
            }
            il.gcFree(pin);
        }
        bool Active(UnityIl2CppBridge& il,void* director,void* track,void* player,double t) const{
            if(!binding || !muted || !director || !track || !player ||
               !external::StageWindClock::Active(spans,t)) return false;
            void* args[]{track};
            return !il.ReadValue<bool>(muted,track,true) && il.Invoke(binding,director,args)==player;
        }
    };
    std::array<DirectorTrack,nativeActorSlots> directorTracks{};
    std::array<int, nativeActorSlots> bound{};
    std::array<bool, nativeActorSlots> forceAuthoredMotion{}, boundAuthoredMotion{};
    ActorLayout layout;
    NativeActorProps actorProps;
    NativeActorRigMotions actorRigMotions;
    NativeActorMotionVariants actorMotionVariants, actorFaceVariants;
    std::array<std::wstring, nativeActorSlots> selectedFaces{L"auto", L"auto", L"auto"}, boundFaces{};
    std::array<std::wstring, nativeActorSlots> nativeVocalFaces{}, boundVocalFaces{};
    enum class PhysicsHandoff { Idle, Pending, Initialized, Unavailable, Failed, SkippedForComparison };
    std::array<PhysicsHandoff, nativeActorSlots> actorPhysicsHandoffs{};
    struct InitialResetComparison {
        int actor{};
        bool skip{};
        bool complete{};
        std::string beforeBinding, afterBinding, beforeTimeline, afterTimeline, beforeReset, afterReset;
    } initialResetComparison;
    StageFirstEvaluation firstEvaluation;
    StagePhotographyPlayback photographyPlayback;
    StageActorRuntime actorRuntime;
    bool usePlayerClock=true, drivingPlayers{};
    uint64_t heldSamples{}, poseSamples{}, seekResets{}, sampleNs{};
    StageSwingTime swingTime;
    const char* swingOriginStatus{"idle"};
    enum class PhotographyPreparation { Ready, Waiting, Failed };
    struct PausedActorSample {
        double seconds{};
        std::array<PerformerPlacement, nativeActorSlots> settings{};
        Vec alignment{};
        ActorSlotSwitches stagePupils{};
        ActorSlotSwitches freezeHead{};
        bool operator==(const PausedActorSample&) const = default;
    };
    std::optional<PausedActorSample> lastActorSample;
    bool engineLive{};
    NativeLiveBinder* liveBinder{};
    EngineLiveTransport engineTransport, engineCamera;
    void *engineLayout{}, *engineLayoutSetter{};
    ActorSlotSwitches engineLayoutSlots{};
    std::array<void*, nativeActorSlots> engineControllers{};
    std::optional<PausedActorSample> enginePlacement;
    unsigned engineWindSources{};
    StageHeadHold headHold;
    StageFaceOwnership stageFace;
    bool all008Face{};
    struct LiveFace {
        const NativeActorMotionVariants::FaceCurves* alternateEyes{};
        int actor{};
        void* model{};
        const NativeActorMotionVariants::FaceCurves* curves{};
        struct Weight { int index; float saved, sampled; };
        std::vector<Weight> weights;
    };
    std::array<LiveFace, nativeActorSlots> liveFaces{};
    struct FaceProbe {
        int actor{}, frame{-1};
        unsigned framesLeft{}, timelineSamples{}, photoSamples{}, evaluatedChanges{}, photoChanges{}, returnedToPreTimeline{};
        float evaluationDelta{}, photographyDelta{};
        std::vector<float> before, after;
    } faceProbe;
    void* faceProbeFrame{};
    struct ActorLightAnchor {
        std::vector<std::wstring> path;
        size_t slot{};
        void* target{};
        Vec localPosition{};
        Quat localRotation{};
        float headPositionOffsetY = NAN;
        StageHeadLightConstraint headConstraint;
        bool moved{};
    };
    std::vector<ActorLightAnchor> actorLightAnchors;
    unsigned actorLightMovementSlots{};
    bool probeCostumeRhapsodySpotlight{};

    static unsigned ActorLightMovementSlots(std::string_view timeline) {
        // Original root-targeted light cues overlapping a nontrivial authored Root_Body/Move translation.
        constexpr std::pair<std::string_view, unsigned> slots[]{
            {"roar-stage-performance.bundle", 1u},
            {"tln_live_all-002-stage-performance.bundle", 1u},
            {"tln_live_all-003-stage-performance.bundle", 1u},
            {"tln_live_all-004-stage-performance.bundle", 1u},
            {"tln_live_all-005-stage-performance.bundle", 1u},
            {"tln_live_all-006-stage-performance.bundle", 1u},
            {"tln_live_all-007-stage-performance.bundle", 1u},
            {"tln_live_all-008-stage-performance.bundle", 1u},
            {"tln_live_all-009-stage-performance.bundle", 1u},
            {"tln_live_all-010-stage-performance.bundle", 1u},
            {"tln_live_all-012-stage-performance.bundle", 1u},
            {"tln_live_all-015-stage-performance.bundle", 1u},
            {"tln_live_all-018-stage-performance.bundle", 2u},
            {"tln_live_all-019-stage-performance.bundle", 1u},
            {"tln_live_amao-001-stage-performance.bundle", 1u},
            {"tln_live_amao-002-stage-performance.bundle", 1u},
            {"tln_live_amao-004-stage-performance.bundle", 1u},
            {"tln_live_atbm-001-stage-performance.bundle", 1u},
            {"tln_live_atbm-004-stage-performance.bundle", 1u},
            {"tln_live_hkne-001-stage-performance.bundle", 1u},
            {"tln_live_hmsz-002-stage-performance.bundle", 1u},
            {"tln_live_hrnm-002-stage-performance.bundle", 1u},
            {"tln_live_hrnm-004-stage-performance.bundle", 1u},
            {"tln_live_hski-004-stage-performance.bundle", 7u},
            {"tln_live_hume-001-stage-performance.bundle", 1u},
            {"tln_live_hume-002-stage-performance.bundle", 1u},
            {"tln_live_hume-004-stage-performance.bundle", 1u},
            {"tln_live_jsna-001-stage-performance.bundle", 1u},
            {"tln_live_kcna-002-stage-performance.bundle", 1u},
            {"tln_live_kllj-002-stage-performance.bundle", 1u},
            {"tln_live_shro-002-stage-performance.bundle", 1u},
            {"tln_live_shro-004-stage-performance.bundle", 1u},
            {"tln_live_shro-006-stage-performance.bundle", 1u},
            {"tln_live_ssmk-002-stage-performance.bundle", 1u},
            {"tln_live_ssmk-004-stage-performance.bundle", 1u},
            {"tln_live_ttmr-002-stage-performance.bundle", 1u},
            {"tln_live_unit-001-stage-performance.bundle", 7u},
            {"tln_live_unit-002-stage-performance.bundle", 7u},
            {"tln_live_unit-004-stage-performance.bundle", 3u},
            {"tln_live_unit-005-stage-performance.bundle", 3u},
        };
        const auto found = std::find_if(std::begin(slots), std::end(slots),
            [timeline](const auto& binding) { return binding.first == timeline; });
        return found == std::end(slots) ? 0u : found->second;
    }
    StageActorLightLookAt actorLightLookAt;
    void *actorLightSetPosition{}, *actorLightSetLocalPose{}, *actorLightAnimatorType{}, *actorLightFindAnimator{}, *actorLightGetBone{};

    void RestoreActorLightAnchor(UnityIl2CppBridge& il, ActorLightAnchor& anchor) {
        if (anchor.headConstraint.Bound()) anchor.headConstraint.Sync(il,nullptr,0.f);
        auto* target = anchor.target ? il.gcTarget(anchor.target) : nullptr;
        if (target && anchor.moved) {
            void* args[]{anchor.localPosition.data(), anchor.localRotation.data()};
            il.InvokeSetter(actorLightSetLocalPose, target, args);
        }
        anchor.moved = false;
    }

    void BindActorLightAnchors(UnityIl2CppBridge& il, int scene, const GakuMotion::jsonlite::Value* anchors) {
        if ((!anchors || !anchors->IsArray()) && !actorLightMovementSlots) return;
        auto* tr = il.FindClass("UnityEngine", "Transform");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* animator = il.FindClass("UnityEngine", "Animator");
        if (!tr || !getPosition || !getRotation || !setPose) return;
        auto* parent = il.classGetMethod(tr, "get_parent", 0);
        auto* localPosition = il.classGetMethod(tr, "get_localPosition", 0);
        auto* localRotation = il.classGetMethod(tr, "get_localRotation", 0);
        actorLightSetLocalPose = il.FindMethodWithParams(tr, "SetLocalPositionAndRotation", 2, "Vector3", "Quaternion");
        actorLightSetPosition = il.classGetMethod(tr, "set_position", 1);
        if (!parent || !localPosition || !localRotation || !actorLightSetLocalPose) return;
        if (go && animator) {
            actorLightAnimatorType = il.typeGetObject(il.classGetType(animator));
            actorLightFindAnimator = il.FindMethodWithParams(go, "GetComponentInChildren", 1, "System.Type");
            actorLightGetBone = il.FindMethodWithParams(animator, "GetBoneTransform", 1, "HumanBodyBones");
        }
        if (anchors && anchors->IsArray()) for (const auto& row : anchors->arrayItems) {
            const auto* path = row.Find("virtualActorPath");
            if (!path || !path->IsArray() || !path->Size() || path->Size() > 2) continue;
            const auto name = path->At(0)->AsString("");
            const int slot = name == "VirtualActor_00" ? 0 : name == "VirtualActor_01" ? 1 : name == "VirtualActor_02" ? 2 : -1;
            if (slot < 0) continue;
            ActorLightAnchor anchor;
            anchor.slot = static_cast<size_t>(slot);
            for (const auto& part : path->arrayItems) {
                const auto segment = part.AsString("");
                anchor.path.emplace_back(segment.begin(), segment.end());
            }
            if (anchor.path.size() == 2 && anchor.path.back() == L"Head")
                anchor.headPositionOffsetY = row.FloatPath("headPositionOffsetY", NAN);
            if (std::none_of(actorLightAnchors.begin(), actorLightAnchors.end(),
                [&](const auto& existing) { return existing.path == anchor.path; }))
                actorLightAnchors.push_back(std::move(anchor));
        }
        constexpr std::array names{L"VirtualActor_00", L"VirtualActor_01", L"VirtualActor_02"};
        for (size_t slot = 0; slot < names.size(); ++slot) {
            if (!(actorLightMovementSlots & (1u << slot))) continue;
            if (std::any_of(actorLightAnchors.begin(), actorLightAnchors.end(), [slot](const auto& anchor) {
                return anchor.slot == slot && anchor.path.size() == 1;
            })) continue;
            ActorLightAnchor anchor;
            anchor.path.emplace_back(names[slot]);
            anchor.slot = slot;
            actorLightAnchors.push_back(std::move(anchor));
        }
        std::stable_sort(actorLightAnchors.begin(), actorLightAnchors.end(),
            [](const auto& a, const auto& b) { return a.path.size() < b.path.size(); });
        Visit(il, tr, scene, [&](void* component, void* owner) {
            const auto name = Name(il, owner);
            for (auto& anchor : actorLightAnchors) {
                if (anchor.target || anchor.path.back() != name) continue;
                auto* ancestor = component;
                bool exact = true;
                for (auto part = anchor.path.rbegin(); part != anchor.path.rend(); ++part) {
                    auto* go = ancestor ? il.Invoke(il.mComponentGetGo, ancestor) : nullptr;
                    if (!go || Name(il, go) != *part) { exact = false; break; }
                    ancestor = il.Invoke(parent, ancestor);
                }
                if (!exact || ancestor) continue;
                anchor.localPosition = il.ReadValue<Vec>(localPosition, component, {NAN,NAN,NAN});
                anchor.localRotation = il.ReadValue<Quat>(localRotation, component, {NAN,NAN,NAN,NAN});
                if (!std::all_of(anchor.localPosition.begin(), anchor.localPosition.end(), [](float x) { return std::isfinite(x); }) ||
                    !std::all_of(anchor.localRotation.begin(), anchor.localRotation.end(), [](float x) { return std::isfinite(x); }))
                    continue;
                anchor.target = il.gcNew(component, false);
                if (engineLive && anchor.target && std::isfinite(anchor.headPositionOffsetY))
                    anchor.headConstraint.Bind(il,owner);
            }
        }, true);
    }
    StagePupilControl pupilControl;
    struct ActorSweat {
        AuthoredScalarCurve curve;
        void* target{};
        float previous{};
        float written = NAN;
        float observed = -1.f;
        float desired = NAN;
        unsigned overriddenWrites{};
    };
    std::array<ActorSweat, nativeActorSlots> actorSweat;
    void *sweatType{}, *sweatGetComponent{}, *sweatGet{}, *sweatSet{};
    StageSweatParticles sweatParticles;
    struct CameraOverlay {void* handle; float offset;};
    std::vector<CameraOverlay> cameraOverlays;
    void *overlayForward{}, *overlayNear{};
    uint64_t overlayCorrections{};
    // Preserve the native depth when the component is already in front of
    // the lens. Only recover a stale/occluded plane from its own offset.
    static float OverlayDistance(Vec delta,Vec forward,float clip,float offset) {
        float along=0;
        for(int i=0;i<3;++i) along+=delta[i]*forward[i];
        if(!std::isfinite(along+clip+offset) || clip<0 || offset<=0) return -1;
        float lateral=0;
        for(int i=0;i<3;++i) {
            float error=delta[i]-along*forward[i];
            lateral+=error*error;
        }
        return along>clip && lateral<1.e-8f ? along : clip+offset;
    }
    void *overlayCameraUpdated{}, *overlayActive{};
    uint64_t overlaySynced{};
    size_t overlayLastActive{};

    // The director may have sampled a different pose before Stage writes
    // the final output pose and projection. Let the authored component
    // compute both near-plane placement and scale from the output Brain.
    void SyncCameraOverlays(UnityIl2CppBridge& il,void* camera,void* finalPose=nullptr) {
        overlayLastActive=0;
        if(cameraOverlays.empty() || !camera || !brainOutput) return;
        auto* brain=stageOutput.Brain(il);
        if(!brain || il.Invoke(brainOutput,brain)!=camera) return;
        void* args[]{brain};
        Vec pos{},axis{};
        Quat rot{};
        float clip=NAN;
        if(finalPose && overlayForward && overlayNear && setPose){
            pos=il.ReadValue<Vec>(getPosition,finalPose,{NAN,NAN,NAN});
            axis=il.ReadValue<Vec>(overlayForward,finalPose,{NAN,NAN,NAN});
            rot=il.ReadValue<Quat>(getRotation,finalPose,{NAN,NAN,NAN,NAN});
            clip=il.ReadValue<float>(overlayNear,camera,NAN);
        }
        for(auto [handle,offset]:cameraOverlays) {
            auto* overlay=il.gcTarget(handle);
            if(overlay && il.ReadBool(overlayActive,overlay) &&
               il.InvokeSetter(overlayCameraUpdated,overlay,args)) {
                ++overlayLastActive;
                ++overlaySynced;
                if(!std::isfinite(clip+rot[0]+rot[1]+rot[2]+rot[3]) || !(offset>0)) continue;
                auto* go=il.Invoke(il.mComponentGetGo,overlay);
                auto* target=go?il.Invoke(getTransform,go):nullptr;
                if(!target || target==finalPose) continue;
                auto delta=il.ReadValue<Vec>(getPosition,target,{NAN,NAN,NAN});
                for(int i=0;i<3;++i) delta[i]-=pos[i];
                float distance=OverlayDistance(delta,axis,clip,offset);
                if(!(distance>clip)) continue;
                Vec world=pos;
                for(int i=0;i<3;++i) world[i]+=distance*axis[i];
                void* pose[]{world.data(),rot.data()};
                if(il.InvokeSetter(setPose,target,pose)){
                    ++overlayCorrections;
                    waterEffects.RecordPlacement(il,target,distance);
                }
            }
        }
    }
    float activeSweat = -1.f;
    GakuHookService sweatHooks{};
    void* sweatSetterAddress{};
    UnityIl2CppBridge* sweatBridge{};
    bool writingSweat{};
    using SweatSetter = void (*)(void*, float, void*);
    static inline SweatSetter originalSweatSetter{};
    static inline thread_local NativePerformance* sweatOwner{};

    static void InterceptSweatSetter(void* actor, float value, void* method) {
        auto* self = sweatOwner;
        if (self && !self->writingSweat) {
            for (auto& slot : self->actorSweat) {
                if (!std::isfinite(slot.desired) || !slot.target ||
                    self->sweatBridge->gcTarget(slot.target) != actor) continue;
                slot.previous = value;
                if (value != slot.desired) ++slot.overriddenWrites;
                slot.written = slot.desired;
                value = slot.desired;
                break;
            }
        }
        originalSweatSetter(actor, value, method);
    }

    bool ConnectSweatSetter(UnityIl2CppBridge& il, const GakuHostApi& host) {
        auto* address = sweatSet ? *static_cast<void**>(sweatSet) : nullptr;
        if (!address || !host.queryService || host.queryService(host.hostContext, GAKU_SERVICE_HOOKS,
            1, sizeof(sweatHooks), &sweatHooks) != GAKU_OK || !sweatHooks.acquire || !sweatHooks.release)
            return false;
        if (sweatHooks.acquire(sweatHooks.context, address, reinterpret_cast<void*>(&InterceptSweatSetter),
            reinterpret_cast<void**>(&originalSweatSetter)) != GAKU_OK) return false;
        sweatSetterAddress = address;
        sweatBridge = &il;
        return true;
    }
    struct ProportionIkLimb {
        void* goal{};
        std::array<void*, 3> bones{};
        std::array<Quat, 3> original{}, written{};
        Vec endpoint{};
        Quat rotation{};
        float weight{};
    };
    struct PlacementLease {
        int id{};
        void* root{};
        Vec position{};
        Quat rotation{};
        Vec lastPosition{};
        Vec lastPhysicsPosition{};
        bool hasLastPosition{};
        Quat lastRotation{};
        void* proportionBone{};
        Vec originalBoneScale{}, writtenBoneScale{};
        Vec proportionPlacementOffset{};
        Vec pivotBase{}, pivotWritten{};
        bool pivotOwned{};
        unsigned lateOverrides{};
        float proportionFactor{1.f};
        bool searchedIk{};
        std::array<ProportionIkLimb, 4> ik{};
    };
    void *ikRotationFromTo{}, *ikGetLocalRotation{}, *ikSetLocalRotation{}, *ikSetWorldRotation{};
    using PlacementLeases = std::array<PlacementLease, nativeActorSlots>;
    PlacementLeases placementLeases{}, preparingPlacements{};
    PlacementLeases engineScales{};
    void *readScalePivot{}, *writeScalePivot{}, *inverseLayoutVector{};
    std::array<StagePhotographySettling, nativeActorSlots> settlingPhotography{};
    std::array<int, nativeActorSlots> preparingCast{};
    std::array<PerformerPlacement, nativeActorSlots> preparingSettings{};
    Vec preparingAlignment{};
    ULONGLONG photographyDeadline{};
    struct ActorRigLease {
        int id{};
        void* effector{};
        float eyeWeight = NAN;
        bool photographyGazeLeased{}, photographyGazeEnabled{};
        void* eyeCorrectionController{};
        float eyeCorrectionWeight = NAN;
        void* lookAtController{};
        bool lookAtAutoDisabled{}, lookAtSearched{};
        StageSceneDriver lookAtDriver, gazeDriver;
        ULONGLONG nextLookAtSearch{};
    };
    std::array<ActorRigLease, nativeActorSlots> actorRigLeases{};
    std::array<StageSceneDriver, nativeActorSlots> faceCorrections{};
    void *sceneBehaviour{}, *sceneEnabled{}, *setSceneEnabled{}, *photoLookAtType{}, *faceCorrectionType{}, *faceCorrectionField{};

    void HoldSceneDriver(UnityIl2CppBridge& il, StageSceneDriver& driver, void* object, void* expected) {
        auto* klass = object && actorObjectClass ? actorObjectClass(object) : nullptr;
        if (!klass || !expected || !sceneBehaviour || !actorClassAssignable ||
            !actorClassAssignable(expected, klass) || !actorClassAssignable(sceneBehaviour, klass))
            object = nullptr;
        driver.Hold(il, object, objectAlive, sceneEnabled, setSceneEnabled);
    }

    void ReleaseSceneDrivers(UnityIl2CppBridge& il) {
        for (auto& driver : faceCorrections) driver.Release(il, objectAlive, sceneEnabled, setSceneEnabled);
        for (auto& lease : actorRigLeases) ReleaseActorRig(il, lease);
    }
    void *getActorEffector{}, *actorEyeWeight{}, *actorEyeEffectorClass{};
    void *lookAtControllerType{}, *lookAtActor{}, *getDisableLookAtAuto{}, *setDisableLookAtAuto{};
    void *photographyGazeClass{}, *photographyGazeEnabledField{}, *getAnimationEffector{};
    void *getEyeCorrection{}, *setEyeCorrection{};
    void* (*actorObjectClass)(void*){};
    bool (*actorClassAssignable)(void*, void*){};
    void* eulerMethod{};
    void* objectAlive{};
    HifActorTimeline hifTimeline;
    std::array<void*, 4> hifMotionTracks{};
    void *actorDirector{}, *cameraDirector{}, *cameraHandle{}, *cameraTransform{};
    StageOutputCamera stageOutput;
    void *cinemachineTrack{}, *enableBrain{}, *manualBrainUpdate{}, *brainOutput{}, *activeVirtualCamera{}, *activeBlend{};
    void *playCameraGraph{}, *rebindCameraOutputs{};
    void *brainUpdateMode{};
    void (*writeField)(void*, void*, void*){};
    bool nativeCameraBinding{}, nativeCameraSample{}, authoredCameraSample{};
    bool cameraOutputLogged{}, lastLoggedNativeSample{};
    GakuLogService cameraLog{};
    void* lensField{};
    void* focalLengthField{};
    void* (*boxField)(void*, void*){};
    void (*readField)(void*, void*, void*){};
    void* focusObjectActive{};
    struct FocusConstraintApi {
        void *count{}, *source{}, *active{}, *enabled{}, *axes{}, *weight{}, *offset{};
    } focusApi;
    struct FocusSource { void* transform{}; float weight{}; };
    FocusSource SingleFocusSource(UnityIl2CppBridge& il, void* constraint) const {
        if (!constraint || !focusApi.count || !focusApi.source ||
            il.ReadValue<int>(focusApi.count, constraint, -1) != 1) return {};
        int index = 0;
        void* args[]{&index};
        return il.ReadValue<FocusSource>(focusApi.source, constraint, {}, args);
    }
    void *getTransform{}, *getPosition{}, *getRotation{}, *setPose{}, *getFov{}, *setFov{};
    void *getProjection{}, *setProjection{}, *resetProjection{}, *getPixelWidth{}, *getPixelHeight{};
    void *setPhysicalCamera{}, *setCameraFocalLength{}, *getCameraFocalLength{};
    void *getPhysicalCamera{}, *getSensorSize{}, *setSensorSize{};
    float sampledFocalLength{};
    struct CameraFine {
        float heightCm{}, zoom{1.f}, focusM{}, spread{1.f};
        float Focus(float source) const {
            return focusM==0.f || !std::isfinite(source) || source<=.05f ? source : std::max(.051f,source+focusM);
        }
    } fine;
    void* setOutputPosition{};
    Vec outputBase{}, outputWritten{};
    bool outputShifted{};
    void RestoreOutputHeight(UnityIl2CppBridge& il) {
        if (!std::exchange(outputShifted,false) || !cameraTransform) return;
        auto* tr=il.gcTarget(cameraTransform);
        if (!ActorObjectAlive(il,tr)) return;
        auto pos=il.ReadValue<Vec>(getPosition,tr,{NAN,NAN,NAN});
        if (!FinitePosition(pos) || std::abs(pos[1]-outputWritten[1])>.00001f) return;
        pos[1]=outputBase[1];
        void* args[]{pos.data()};
        il.InvokeSetter(setOutputPosition,tr,args);
    }
    void ShiftOutputHeight(UnityIl2CppBridge& il,void* tr) {
        if (fine.heightCm==0.f || !setOutputPosition || !tr) return;
        auto pos=il.ReadValue<Vec>(getPosition,tr,{NAN,NAN,NAN});
        if (!FinitePosition(pos)) return;
        if (outputShifted && std::abs(pos[1]-outputWritten[1])<.00001f) return;
        outputBase=pos;
        pos[1]+=fine.heightCm*.01f;
        void* args[]{pos.data()};
        outputShifted=il.InvokeSetter(setOutputPosition,tr,args);
        if (outputShifted) outputWritten=pos;
    }
    void *getScreenWidth{}, *getScreenHeight{}, *getCameraRect{}, *setCameraRect{};
    void *setCameraAspect{}, *resetCameraAspect{};
    std::array<float, 4> originalCameraRect{};
    bool nativeFilmGate{};
    StageProjection presetProjection{};
    bool presetProjectionActive{};
    float presetDisplayAspect{};
    void* getPresentationRect{};
    bool usePresetDepth = true;
    StageLetterbox letterbox;
    StagePresentationFit presentationFit;
    bool textureLetterbox{};
    void* photoUiRoot{};
    ULONGLONG nextPhotoUiProbe{};
    const char* presetLensSource{"idle"};
    float liveLensAspect = 2.35f, liveLensSensorHeight = 24.f;
    void *stop{}, *rebuild{}, *evaluate{}, *setTime{}, *setBinding{}, *clearBinding{};
    void *cameraGetParent{}, *cameraInversePoint{}, *cameraTransformPoint{}, *cameraSetLocalPose{};
    void *(*readObjectField)(void*, void*){};
    void *getRenderShadows{}, *setRenderShadows{}, *shadowCameraHandle{};
    bool originalRenderShadows{}, nativeRenderShadows{}, stageShadowsConfirmed{};
    void* shadowOwnerHandle{};
    int actorShadowRendererFeature{-1};
    int actorShadowPassSupports{-1};
    int actorShadowMapAllocated{-1};
    int64_t actorShadowFilterMask{-1};
    void *actorShadowFilterField{}, *shadowFilterMaskField{};
    float actorShadowPassStrength{-1.f};
    ULONGLONG nextShadowPassProbe{};
    unsigned shadowTransitions{};
    void* shadowFeatureHandle{};
    void *actorShadowPassField{}, *actorShadowSupportsField{};
    void *actorShadowMapField{}, *actorShadowDataField{}, *actorShadowStrengthField{};
    int photographyVolumeMask{-1};
    bool focusConfirmed{}, volumeFocusConfirmed{};
    float sampledFocusDistance{};
    float signedFocusDepth{NAN};
    const char* focusBinding = "native";
    int focusActorSlot = -1;
    uint32_t sampledDepthVolumeMask{};
    const char* focusStatus{"idle"};
    NativeFocusVolume focusVolume;
    NativeBackgroundCanvas backgroundCanvas;
    NativeTitanOverlay titanOverlay;
    StageSubtitleOverlay stageSubtitle, stageSubtitleChinese;
    double backgroundTime{};
    bool backgroundEnabled{};
    StageCasterAudit casterAudit;
    NativeDirectionalLighting directional;
    StageCameraSpotlights cameraSpotlights;
    bool cameraSpotlightsEnabled{};
    double cameraSpotlightTime{-1.};
    StageLightingProbe lightingProbe;
    StageLightingProbe::Clock lightingProbeClock;
    void *lightShaft{}, *getShaftIntensity{}, *getShaftEnabled{};
    bool shaftEnabled{};
    float shaftIntensity{-1.f};
    bool casterRecovery{true};
    bool auditRecovery{true};
    std::array<int, nativeActorSlots> auditCast{};
    ULONGLONG nextCasterProbe{};
    void *monitorCamera{}, *monitorGetTexture{}, *monitorTextureCreated{};
    bool monitorTextureReady{};
    bool virtualActorEffectEnabled{};
    bool useVirtualActorEffect{true}, virtualActorEffectDirty{};
    StageVirtualActorEffect virtualActorEffect;
    StageMonitorLinks monitorLinks;
    StageVirtualCast virtualCast;
    unsigned nativeHeadMask{};
    unsigned alignedHeadMask{};
    uint64_t headCorrections{};
    bool refreshVirtualCast{};
    StageWaterEffects waterEffects;
    void* monitorFovField{};
    bool monitorUsesPhysicalLens{};
    struct MonitorSource {
        float originalFov{}, appliedFov{}, sampledFocal{};
        void *camera{}, *update{}, *setEnabled{}, *setPriority{};
        int originalPriority{};
        bool activated{};
        struct Part { void *handle, *setter; };
        std::vector<Part> parts;
    };
    std::vector<MonitorSource> monitorSources;
    uint64_t monitorOriginalSceneMask{}, monitorAppliedSceneMask{};

    void BindCameraSource(UnityIl2CppBridge& il, void* source, int scene,
                           const actor_parameter_probe::Reflection& reflect, std::vector<MonitorSource>& leases) {
        if (!source || !reflect.objectClass) return;
        auto* owner = il.Invoke(il.mComponentGetGo, source);
        if (!owner || il.ReadSceneHandle(owner) != scene) return;
        for (const auto& existing : leases)
            if (il.gcTarget(existing.camera) == source) return;
        auto* klass = reflect.objectClass(source);
        auto* enabled = il.classGetMethod(klass, "get_enabled", 0);
        auto* getPriority = il.classGetMethod(klass, "get_Priority", 0);
        MonitorSource lease;
        lease.update = il.classGetMethod(klass, "InternalUpdateCameraState", 2);
        lease.setEnabled = il.classGetMethod(klass, "set_enabled", 1);
        lease.setPriority = il.classGetMethod(klass, "set_Priority", 1);
        if (!enabled || !getPriority || !lease.update || !lease.setEnabled || !lease.setPriority) return;
        lease.camera = il.gcNew(source, false);
        if (!lease.camera) return;
        // Keep monitor sources out of the main Brain's automatic camera selection.
        if (!il.ReadBool(enabled, source)) {
            lease.originalPriority = il.ReadValue<int>(getPriority, source, 10);
            int priority = -1000;
            void* priorityArgs[]{&priority};
            if (!il.InvokeSetter(lease.setPriority, source, priorityArgs)) {
                Release(il, lease.camera);
                return;
            }
            bool on = true;
            void* args[]{&on};
            lease.activated = il.InvokeSetter(lease.setEnabled, source, args);
            if (!lease.activated) {
                priority = lease.originalPriority;
                il.InvokeSetter(lease.setPriority, source, priorityArgs);
                Release(il, lease.camera);
                return;
            }
        }
        // The converter disabled the virtual camera's own pipeline as well.
        auto* pipeline = reflect.Object(source, "m_ComponentOwner");
        auto* component = il.FindClass("UnityEngine", "Component");
        auto* get = component ? il.FindMethodWithParams(component, "GetComponent", 1, "System.Type") : nullptr;
        if (pipeline && get) {
            for (const char* name : {"CinemachinePipeline", "CinemachineTransposer", "CinemachineComposer"}) {
                auto* type = il.FindClass("Cinemachine", name);
                if (!type) continue;
                void* args[]{il.typeGetObject(il.classGetType(type))};
                auto* part = args[0] ? il.Invoke(get, pipeline, args) : nullptr;
                auto* getter = il.classGetMethod(type, "get_enabled", 0);
                auto* setter = il.classGetMethod(type, "set_enabled", 1);
                if (!part || !getter || !setter || il.ReadBool(getter, part)) continue;
                auto* handle = il.gcNew(part, false);
                bool on = true;
                void* enable[]{&on};
                if (handle && il.InvokeSetter(setter, part, enable)) lease.parts.push_back({handle, setter});
                else if (handle) il.gcFree(handle);
            }
        }
        leases.push_back(std::move(lease));
    }

    // Normal endings use a CampusCameraSwitcher, not a Cinemachine cut track.
    struct EndingRig {
        struct Entry { void *camera{}, *director{}, *cart{}; float start{},speed{}; };
        std::array<Entry,6> entries{};
        std::vector<MonitorSource> lease;
        int count{}, choice{}, active{-1}, overrideId{-1}, scene{};
        void *push{}, *pop{}, *cartPosition{}, *enable{}, *follow{}, *look{}, *originalTarget{};
        bool moving{};
    } ending;

    void BindEndingRig(UnityIl2CppBridge& il,int scene,void* brain,void* vc,void* getAsset) {
        auto* cls=il.FindClass("Campus.Common","CampusCameraSwitcher");
        auto* switchable=il.FindClass("Campus.Common","CampusSwitchableCamera");
        auto* cart=il.FindClass("Cinemachine","CinemachineDollyCart");
        auto* behaviour=il.FindClass("UnityEngine","Behaviour");
        if(!cls || !switchable || !vc || !brain || !cart || !behaviour || !getAsset ||
           !brainUpdateMode || !writeField || !manualBrainUpdate || !brainOutput || !activeVirtualCamera ||
           !lensField || !focalLengthField || !boxField || !readField || !engineCamera.Ready()) return;
        auto method=il.classGetMethod(cls,"GetCamera",1);
        auto count=il.classGetMethod(cls,"get_CameraCount",0);
        auto dolly=il.classGetMethod(switchable,"GetCinemachineDollyCart",0);
        ending.push=il.classGetMethod(brain,"SetCameraOverride",5);
        ending.pop=il.classGetMethod(brain,"ReleaseCameraOverride",1);
        ending.enable=il.classGetMethod(behaviour,"set_enabled",1);
        ending.cartPosition=il.classGetMethod(cart,"SetCartPosition",1);
        ending.follow=il.classGetMethod(vc,"set_Follow",1);
        ending.look=il.classGetMethod(vc,"set_LookAt",1);
        if(!method || !count || !dolly || !ending.push || !ending.pop || !ending.enable ||
           !ending.cartPosition || !ending.follow || !ending.look) return;
        void* owner{}; int found=0;
        Visit(il,cls,scene,[&](void* obj,void*){owner=obj; ++found;},true);
        if(found!=1 || il.ReadValue<int>(count,owner)!=6) return;
        const actor_parameter_probe::Reflection fields;
        if(!fields.objectClass || !fields.readField) return;
        for(int i=0;i<6;++i) {
            void* args[]{&i};
            auto* entry=il.Invoke(method,owner,args);
            if(!entry || fields.objectClass(entry)!=switchable) return;
            auto* cam=fields.Object(entry,"virtualCamera");
            auto* director=fields.Object(entry,"director");
            auto* go=cam?il.Invoke(il.mComponentGetGo,cam):nullptr;
            if(!go || il.ReadSceneHandle(go)!=scene || !director || il.Invoke(il.mComponentGetGo,director)!=go) return;
            auto& item=ending.entries[i];
            item.camera=il.gcNew(cam,false);
            if(!item.camera) return;
            if(il.Invoke(getAsset,director) && !(item.director=il.gcNew(director,false))) return;
            if(auto* obj=il.Invoke(dolly,entry)) {
                int kind{};
                auto* start=fields.Field(obj,"m_Position",kind);
                if(!start || kind!=0x0c) return;
                fields.readField(obj,start,&item.start);
                auto* speed=fields.Field(obj,"m_Speed",kind);
                if(!speed || kind!=0x0c) return;
                fields.readField(obj,speed,&item.speed);
                if(!(item.cart=il.gcNew(obj,false))) return;
            }
        }
        ending.scene=scene;
        ending.count=6;
        cameraBound=true;
    }

    void DropEndingView(UnityIl2CppBridge& il) {
        if(ending.active<0) return;
        auto& item=ending.entries[ending.active];
        if(ending.overrideId>=0) {
            void* args[]{&ending.overrideId};
            if(auto* brain=stageOutput.Brain(il)) il.InvokeSetter(ending.pop,brain,args);
            ending.overrideId=-1;
        }
        bool off=false; void* disable[]{&off};
        if(item.cart) il.InvokeSetter(ending.enable,il.gcTarget(item.cart),disable);
        if(item.director) {
            auto* director=il.gcTarget(item.director);
            il.Invoke(stop,director);
            il.InvokeSetter(ending.enable,director,disable);
        }
        if(ending.originalTarget) {
            void* args[]{il.gcTarget(ending.originalTarget)};
            il.InvokeSetter(ending.follow,il.gcTarget(item.camera),args);
            il.InvokeSetter(ending.look,il.gcTarget(item.camera),args);
            Release(il,ending.originalTarget);
        }
        engineCamera.RestoreRate(il);
        engineCamera.Stopped();
        RestoreSources(il,ending.lease,false);
        ending.active=-1;
        ending.moving=false;
    }

    bool SampleEndingView(UnityIl2CppBridge& il,void* camera,void* transform,double seconds,bool playing,bool seeking) {
        auto* brain=stageOutput.Brain(il);
        if(!brain) return false;
        const bool cut=ending.active!=ending.choice;
        auto& item=ending.entries[ending.choice];
        auto* source=il.gcTarget(item.camera);
        if(!source) return false;
        bool on=true; void* enable[]{&on};
        if(cut) {
            DropEndingView(il);
            ending.active=ending.choice;
            const actor_parameter_probe::Reflection fields;
            BindCameraSource(il,source,ending.scene,fields,ending.lease);
            if(ending.lease.empty()) return false;
            auto* target=fields.Object(source,"m_Follow");
            if(target && target==fields.Object(source,"m_LookAt") &&
               Name(il,il.Invoke(il.mComponentGetGo,target))==L"HeadFace")
                ending.originalTarget=il.gcNew(target,false);
            if(item.director && !il.InvokeSetter(ending.enable,il.gcTarget(item.director),enable)) return false;
            int manual=3;
            writeField(brain,brainUpdateMode,&manual);
            if(!il.InvokeSetter(ending.enable,brain,enable)) return false;
        }
        if(ending.originalTarget) {
            auto actor=std::find_if(actors.begin(),actors.end(),[&](const auto& a){return bound[0] && a.id==bound[0];});
            void* args[]{il.gcTarget(actor!=actors.end() && actor->head?actor->head:ending.originalTarget)};
            if(!il.InvokeSetter(ending.follow,source,args) || !il.InvokeSetter(ending.look,source,args)) return false;
        }
        if(item.director && !engineCamera.Control(il,il.gcTarget(item.director),seconds,!playing,seeking||cut)) return false;
        if(item.cart && (cut || seeking || ending.moving!=playing || !playing)) {
            auto* cart=il.gcTarget(item.cart);
            float distance=item.start+item.speed*float(seconds);
            void* pos[]{&distance}, *run[]{&playing};
            if(!il.InvokeSetter(ending.cartPosition,cart,pos) || !il.InvokeSetter(ending.enable,cart,run)) return false;
            ending.moving=playing;
        }
        float weight=1.f,delta=(cut||seeking)?-1.f:float(std::clamp(seconds-cameraPoseSampleTime,0.,.1));
        void* args[]{&ending.overrideId,nullptr,source,&weight,&delta};
        int token=il.ReadValue<int>(ending.push,brain,-1,args);
        if(token<0) return false;
        ending.overrideId=token;
        if(!il.InvokeSetter(manualBrainUpdate,brain,nullptr) || il.Invoke(brainOutput,brain)!=camera ||
           il.Invoke(activeVirtualCamera,brain)!=source) return false;
        auto* lens=boxField(lensField,source);
        if(!lens) return false;
        readField(lens,focalLengthField,&sampledFocalLength);
        if(!std::isfinite(sampledFocalLength) || sampledFocalLength<=0) return false;
        currentCamera={il.ReadValue<Vec>(getPosition,transform),il.ReadValue<Quat>(getRotation,transform),
            LiveVerticalFieldOfView(sampledFocalLength,liveLensSensorHeight,il.ReadValue<float>(getFov,camera,40.f))};
        sampledBrainPose=currentCamera;
        nativeCameraSample=true;
        authoredCameraSample=sampledAuthoredPoseValid=nativeHeightApplied=nativeHeightOnlyPose=false;
        cameraShot=-1;
        cameraPoseSampleTime=seconds;
        return true;
    }

    // Monitor animation can key m_Lens.FocalLength while leaving FieldOfView
    // at the prefab default. Preserve the rest of the animated LensSettings.
    void SyncMonitorLens(UnityIl2CppBridge& il, MonitorSource& lease, void* source, bool restore) {
        if (!monitorUsesPhysicalLens || !source || !lensField || !monitorFovField || !focalLengthField ||
            !boxField || !readField || !writeField || !il.objectUnbox) return;
        auto* lens = boxField(lensField, source);
        if (!lens) return;
        float focal{}, fov{};
        readField(lens, focalLengthField, &focal);
        readField(lens, monitorFovField, &fov);
        if (!std::isfinite(fov) || fov <= 0.f) return;
        const bool owned = lease.appliedFov > 0.f && std::abs(fov - lease.appliedFov) < 0.0001f;
        if (restore && !owned) return;
        if (!owned) lease.originalFov = fov;
        float next = restore ? lease.originalFov :
            LiveVerticalFieldOfView(focal, liveLensSensorHeight, lease.originalFov);
        lease.sampledFocal = focal;
        if (std::abs(fov - next) < 0.0001f) return;
        writeField(lens, monitorFovField, &next);
        if (auto* value = il.objectUnbox(lens)) {
            writeField(source, lensField, value);
            lease.appliedFov = next;
        }
    }

    void RestoreSources(UnityIl2CppBridge& il, std::vector<MonitorSource>& leases, bool monitor) {
        bool off = false;
        void* disable[]{&off};
        for (auto& lease : leases) {
            auto* source = il.gcTarget(lease.camera);
            if(monitor) SyncMonitorLens(il, lease, source, true);
            if (source && lease.activated) {
                il.InvokeSetter(lease.setEnabled, source, disable);
                void* args[]{&lease.originalPriority};
                il.InvokeSetter(lease.setPriority, source, args);
            }
            for (auto& part : lease.parts) {
                if (auto* value = il.gcTarget(part.handle)) il.InvokeSetter(part.setter, value, disable);
                Release(il, part.handle);
            }
            Release(il, lease.camera);
        }
        leases.clear();
    }

    // The Live panorama selector is independent of the authored camera cut track.
    // Keep its virtual cameras out of the automatic Brain's priority queue.
    std::array<void*,8> panorama{};
    std::vector<MonitorSource> panoramaSource;
    unsigned panoramaMask{}, panoramaChoice{}, panoramaActive{};
    bool panoramaChange{}, panoramaForced{};
    unsigned exclusiveUnit{};
    void *exclusiveFace{}, *exclusiveFind{};
    int exclusiveActor{};
    void *panFollow{}, *panLook{}, *panOriginalFollow{}, *panOriginalLook{};
    void *panState{}, *panPosition{}, *panOrientation{};
    // Native Camera/Exclusive_* references in actor-slot order. The source
    // bundles deliberately reuse camera object names across songs.
    struct ExclusiveSet {
        const char* timeline;
        double start,end;
        std::array<const wchar_t*,3> names;
    };
    static constexpr ExclusiveSet exclusiveSets[]{
        {"tln_live_unit-001-stage-performance.bundle",88.5,105.96666666666667,
         {L"mot_live_unit-001_in_c_032_hski",L"mot_live_unit-001_in_c_032_fktn",L"mot_live_unit-001_in_c_032_ttmr"}},
        {"tln_live_unit-002-stage-performance.bundle",125.46666666666667,143.93333333333334,
         {L"mot_live_unit-001_in_c_079_hume",L"mot_live_unit-001_in_c_079_hmsz",L"mot_live_unit-001_in_c_079_jsna"}},
        {"tln_live_unit-003-stage-performance.bundle",87.06666666666666,102.5,
         {L"mot_live_unit-003_in_c_055_shro",L"mot_live_unit-003_in_c_055_kcna"}},
        {"tln_live_unit-004-stage-performance.bundle",71.1,83.73333333333333,
         {L"mot_live_unit-003_in_c_006_amao",L"mot_live_unit-003_in_c_006_hrnm"}},
        {"tln_live_unit-005-stage-performance.bundle",53.833333333333336,68.16666666666667,
         {L"mot_live_unit-005_in_c_055_kllj",L"mot_live_unit-005_in_c_055_ssmk"}},
        {"tln_live_unit-006-stage-performance.bundle",45.36666666666667,59.666666666666664,
         {L"mot_live_unit-003_in_c_023_amao",L"mot_live_unit-003_in_c_023_atbm"}},
    };
    double ExclusiveStart() const {return exclusiveUnit?exclusiveSets[exclusiveUnit-1].start:0.;}
    double ExclusiveEnd() const {
        if(exclusiveUnit==2 && panoramaChoice==3) return 143.96666666666667;
        return exclusiveUnit?exclusiveSets[exclusiveUnit-1].end:0.;
    }
    bool ExclusiveWindow(double seconds) const {
        return exclusiveUnit && panoramaChoice && float(seconds)>=float(ExclusiveStart()) &&
            float(seconds)<float(ExclusiveEnd());
    }
    void BindPanorama(UnityIl2CppBridge& il, int scene, const std::string& timeline,
                      const std::vector<std::pair<std::wstring,void*>>& lenses) {
        exclusiveUnit=0;
        for(unsigned i=0;i<std::size(exclusiveSets);++i)
            if(timeline==exclusiveSets[i].timeline) exclusiveUnit=i+1;
        if(!exclusiveUnit && !timeline.starts_with("tln_live_all-018-") && !timeline.starts_with("tln_live_all-019-")) return;
        panoramaChange=timeline=="tln_live_all-018-change-stage-performance.bundle";
        auto* holder=il.FindClass("Campus.Common.Panorama","PanoramaCameraHolder");
        bool found=false;
        if(exclusiveUnit) {
            found=true;
            auto* transform=il.FindClass("UnityEngine","Transform");
            exclusiveFind=transform?il.FindMethodWithParams(transform,"Find",1,"System.String"):nullptr;
        } else Visit(il,holder,scene,[&](void*,void*){found=true;},true);
        auto* vc=il.FindClass("Cinemachine","CinemachineVirtualCamera");
        auto* state=il.FindClass("Cinemachine","CameraState");
        if(!found || !vc || !state || !lensField || !focalLengthField || !boxField || !readField) return;
        panState=il.classGetMethod(vc,"get_State",0);
        panPosition=il.classGetMethod(state,"get_FinalPosition",0);
        panOrientation=il.classGetMethod(state,"get_FinalOrientation",0);
        panFollow=il.classGetMethod(vc,"set_Follow",1);
        panLook=il.classGetMethod(vc,"set_LookAt",1);
        if(!panState || !panPosition || !panOrientation || !panFollow || !panLook) return;
        std::array names{L"Focus_Front_bust",L"Focus_Front_waist",L"Focus_Front_full",
            L"Crane_Left",L"Crane_Right",L"Drone",L"Point_Left",L"Point_Right"};
        if(exclusiveUnit) {
            auto& ids=exclusiveSets[exclusiveUnit-1].names;
            std::copy(ids.begin(),ids.end(),names.begin());
        }
        for(size_t i=0;i<(exclusiveUnit?3:names.size());++i) {
            if(!names[i]) continue;
            auto match=[&](const auto& e){return e.first==names[i];};
            if(std::count_if(lenses.begin(),lenses.end(),match)!=1) continue;
            auto* source=std::find_if(lenses.begin(),lenses.end(),match)->second;
            panorama[i]=il.gcNew(source,false);
            if(panorama[i]) panoramaMask|=1u<<i;
        }
    }
    void DropPanorama(UnityIl2CppBridge& il) {
        if(!panoramaSource.empty()) {
            auto* source=il.gcTarget(panoramaSource.front().camera);
            if(source && panOriginalFollow && panOriginalLook) {
                void* follow[]{il.gcTarget(panOriginalFollow)}, *look[]{il.gcTarget(panOriginalLook)};
                il.InvokeSetter(panFollow,source,follow);
                il.InvokeSetter(panLook,source,look);
            }
            RestoreSources(il,panoramaSource,false);
        }
        Release(il,panOriginalFollow);
        Release(il,panOriginalLook);
        Release(il,exclusiveFace);
        exclusiveActor=0;
        panoramaActive=0;
    }
    void SamplePanorama(UnityIl2CppBridge& il,double seconds) {
        // all-018 change Camera / Campus Forced Camera Track: auto, 55.933333 s for 5.5 s.
        panoramaForced=panoramaChoice && panoramaChange && float(seconds)>=float(55.93333333333333)
            && float(seconds)<float(61.43333333333333);
        const unsigned choice=panoramaForced || (exclusiveUnit && !ExclusiveWindow(seconds))?0:panoramaChoice;
        if(choice!=panoramaActive) DropPanorama(il);
        if(!choice) return;
        auto* source=il.gcTarget(panorama[choice-1]);
        auto* owner=source?il.Invoke(il.mComponentGetGo,source):nullptr;
        if(!owner) return;
        if(panoramaSource.empty()) {
            const actor_parameter_probe::Reflection reflect;
            BindCameraSource(il,source,il.ReadSceneHandle(owner),reflect,panoramaSource);
            if(panoramaSource.empty()) return;
            if(choice<=3) {
                auto* f=reflect.Object(source,"m_Follow");
                auto* l=reflect.Object(source,"m_LookAt");
                if(f && l) {
                    panOriginalFollow=il.gcNew(f,false);
                    panOriginalLook=il.gcNew(l,false);
                }
                if(!panOriginalFollow || !panOriginalLook) { DropPanorama(il);return; }
            }
        }
        if(choice<=3) {
            const int id=bound[exclusiveUnit?choice-1:0];
            auto actor=std::find_if(actors.begin(),actors.end(),[&](const auto& a){return id && a.id==id;});
            void* head=actor!=actors.end() && actor->head?il.gcTarget(actor->head):nullptr;
            if(exclusiveUnit) {
                if(!head) {DropPanorama(il);return;}
                if(exclusiveActor!=id) {
                    Release(il,exclusiveFace);
                    exclusiveActor=id;
                    void* path[]{il.stringNew("Head_Face")};
                    if(auto* face=exclusiveUnit!=6 && exclusiveFind?il.Invoke(exclusiveFind,head,path):nullptr)
                        exclusiveFace=il.gcNew(face,false);
                }
                if(exclusiveFace && il.gcTarget(exclusiveFace)) head=il.gcTarget(exclusiveFace);
            }
            void* f[]{head?head:il.gcTarget(panOriginalFollow)}, *l[]{head?head:il.gcTarget(panOriginalLook)};
            if(!il.InvokeSetter(panFollow,source,f) || !il.InvokeSetter(panLook,source,l)) {DropPanorama(il);return;}
        }
        Vec up{0,1,0};
        float delta=-1;
        void* args[]{&up,&delta};
        if(!il.InvokeSetter(panoramaSource.front().update,source,args)) {DropPanorama(il);return;}
        float focal=NAN;
        if(auto* lens=boxField(lensField,source)) readField(lens,focalLengthField,&focal);
        auto* state=il.Invoke(panState,source);
        auto* pin=state?il.gcNew(state,true):nullptr;
        auto* raw=pin?il.objectUnbox(il.gcTarget(pin)):nullptr;
        Vec pos=raw?il.ReadValue<Vec>(panPosition,raw,{NAN,NAN,NAN}):Vec{NAN,NAN,NAN};
        Quat rot=raw?il.ReadValue<Quat>(panOrientation,raw):Quat{};
        if(pin) il.gcFree(pin);
        float norm=0;
        for(float v:rot) norm+=v*v;
        if(!FiniteFocusPoint(pos) || !(norm>.99f && norm<1.01f) || !(focal>0 && std::isfinite(focal))) {
            DropPanorama(il);return;
        }
        panoramaActive=choice;
        currentCamera={pos,rot,LiveVerticalFieldOfView(focal,liveLensSensorHeight,currentCamera.fov)};
        sampledFocalLength=focal;
        nativeCameraSample=nativeHeightApplied=nativeHeightOnlyPose=false;
        authoredCameraSample=true;
        sampledAuthoredPose=currentCamera;
        sampledAuthoredPoseValid=true;
        nativeHeightSource=exclusiveUnit?"exclusive":"panorama";
    }
    void SetMonitorActor(UnityIl2CppBridge& il, void* actor) {
        auto* camera = monitorCamera ? il.gcTarget(monitorCamera) : nullptr;
        auto* owner = actor ? il.Invoke(il.mComponentGetGo, actor) : nullptr;
        if (!camera || !il.mCameraGetOverride || !il.mCameraSetOverride) return;
        auto current = il.ReadValue<uint64_t>(il.mCameraGetOverride, camera);
        if (monitorAppliedSceneMask && current == monitorAppliedSceneMask) {
            void* restore[]{&monitorOriginalSceneMask};
            il.InvokeSetter(il.mCameraSetOverride, camera, restore);
            current = monitorOriginalSceneMask;
        }
        monitorAppliedSceneMask = 0;
        if (!owner || !il.mObjectSceneMask || !il.mCameraSceneMask) return;
        auto mask = il.ReadValue<uint64_t>(il.mCameraSceneMask, camera) |
            il.ReadValue<uint64_t>(il.mObjectSceneMask, owner);
        void* apply[]{&mask};
        if (mask && il.InvokeSetter(il.mCameraSetOverride, camera, apply)) {
            monitorOriginalSceneMask = current;
            monitorAppliedSceneMask = mask;
        }
    }
    int focusVolumeScene{};
    ULONGLONG nextFocusVolumeProbe{};
    void* focusVolumeClass{};
    uint64_t cameraRenderWrites{};
    uint64_t cameraPoseSamples{};
    std::atomic<uint64_t> stageRenderFrames{};
    int lastStageRenderFrame{-1};
    uint64_t repeatedStageBegins{}, sourceBegins{}, outputBegins{};
    int cameraShot{-1};
    int presentedShot{-1};
    const char* cameraFailure{};
    CameraPose currentCamera{};
    CameraPose sampledBrainPose{}, sampledAuthoredPose{};
    double cameraPoseSampleTime{};
    const char* nativeHeightSource{"none"};
    bool nativeHeightApplied{};
    bool nativeHeightOnlyPose{};
    struct NativeHeightBinding {
        void *component{}, *originalVirtualActor{}, *originalActor{}, *actor{}, *setActor{}, *setVirtual{};
        void *actorField{}, *getVirtual{};
        int slot{-1};
    } nativeHeightBinding;
    UnityIl2CppBridge* cameraBridge{};
    std::atomic<DWORD> cameraThread{};
    bool observingWrites{};
    bool writingCamera{};
    bool currentCameraValid{}, sampledAuthoredPoseValid{};
    uint64_t actorSession{};
    int discoveredScene{};
    void* photoLetterboxTexture{};
    int photoProbeOwner{}, photoProbeWidth{}, photoProbeHeight{};
    bool photoProbeBars{};
    void* photoOverlayRoot{};
    ULONGLONG nextPhotoOverlayProbe{};
    const char* letterboxParent = "unbound";
    unsigned letterboxNativeSurfaces{};
    unsigned probeTicks{};
    CameraWriteWatchdog cameraWatchdog{};
    ULONGLONG cameraBeginMs{}, cameraEndMs{};
    StageSwingProbe swingProbe;
    bool bindingValid{};
    bool cameraBound{};

    static std::wstring Name(UnityIl2CppBridge& il, void* object) {
        return LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, object));
    }

    template<class Visitor>
    static void Visit(UnityIl2CppBridge& il, void* klass, int scene, Visitor visit, bool includeInactive = false) {
        if (!klass) return;
        void* args[]{il.typeGetObject(il.classGetType(klass)), &includeInactive};
        auto* list = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
        auto* pin = list ? il.gcNew(list, true) : nullptr;
        if (!pin) return;
        auto** items = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
        for (uintptr_t i = 0, count = il.arrayLength(list); i < count; ++i) {
            auto* go = items[i] ? il.Invoke(il.mComponentGetGo, items[i]) : nullptr;
            if (go && (!scene || il.ReadSceneHandle(go) == scene)) visit(items[i], go);
        }
        il.gcFree(pin);
    }

    bool Evaluate(UnityIl2CppBridge& il, void* director, double time) {
        void* args[]{&time};
        return director && il.InvokeSetter(setTime, director, args) && il.InvokeSetter(evaluate, director, nullptr);
    }

    bool EvaluateStageActors(UnityIl2CppBridge& il,void* director,double time,bool traceFirst) {
        if(traceFirst) firstEvaluation.Begin(il);
        const bool evaluated=Evaluate(il,director,time);
        if(traceFirst) firstEvaluation.Finish(il,evaluated);
        return evaluated;
    }

    void ClearActors(UnityIl2CppBridge& il) {
        for (const auto& actor : actors) {
            il.gcFree(actor.player);
            if (actor.root) il.gcFree(actor.root);
            if (actor.movementRoot) il.gcFree(actor.movementRoot);
            if (actor.head) il.gcFree(actor.head);
            if (actor.controller) il.gcFree(actor.controller);
            if (actor.animation) il.gcFree(actor.animation);
            for (auto* eye : actor.eyes) if (eye) il.gcFree(eye);
            if (actor.rightHand) il.gcFree(actor.rightHand);
            if (actor.leftHand) il.gcFree(actor.leftHand);
            if (actor.seatPelvis) il.gcFree(actor.seatPelvis);
        }
        actors.clear();
    }

    void RestoreSweat(UnityIl2CppBridge& il, ActorSweat& slot) {
        slot.desired = NAN;
        auto* target = slot.target ? il.gcTarget(slot.target) : nullptr;
        void* aliveArgs[]{target};
        if (target && std::isfinite(slot.written) && slot.written != slot.previous &&
            il.ReadValue<bool>(objectAlive, nullptr, false, aliveArgs) &&
            il.ReadValue<float>(sweatGet, target, NAN) == slot.written) {
            void* args[]{&slot.previous};
            il.InvokeSetter(sweatSet, target, args);
        }
        Release(il, slot.target);
        slot.written = NAN;
        slot.overriddenWrites = 0;
    }

    static void Release(UnityIl2CppBridge& il, void*& handle) {
        if (handle) il.gcFree(handle);
        handle = nullptr;
    }

    bool ActorObjectAlive(UnityIl2CppBridge& il, void* object) const {
        void* args[]{object};
        return object && objectAlive && il.ReadValue<bool>(objectAlive, nullptr, false, args);
    }

    void ReleaseActorRig(UnityIl2CppBridge& il, ActorRigLease& lease) {
        auto* effector = lease.effector ? il.gcTarget(lease.effector) : nullptr;
        if (ActorObjectAlive(il, effector)) {
            if (lease.photographyGazeLeased && photographyGazeEnabledField)
                writeField(effector, photographyGazeEnabledField, &lease.photographyGazeEnabled);
            if (actorEyeWeight && std::isfinite(lease.eyeWeight))
                writeField(effector, actorEyeWeight, &lease.eyeWeight);
        }
        Release(il, lease.effector);
        auto* controller = lease.eyeCorrectionController ? il.gcTarget(lease.eyeCorrectionController) : nullptr;
        if (ActorObjectAlive(il, controller) && std::isfinite(lease.eyeCorrectionWeight)) {
            void* args[]{&lease.eyeCorrectionWeight};
            il.InvokeSetter(setEyeCorrection, controller, args);
        }
        Release(il, lease.eyeCorrectionController);
        auto* lookAt = lease.lookAtController ? il.gcTarget(lease.lookAtController) : nullptr;
        if (ActorObjectAlive(il, lookAt)) {
            void* args[]{&lease.lookAtAutoDisabled};
            il.InvokeSetter(setDisableLookAtAuto, lookAt, args);
        }
        lease.lookAtDriver.Release(il, objectAlive, sceneEnabled, setSceneEnabled);
        lease.gazeDriver.Release(il, objectAlive, sceneEnabled, setSceneEnabled);
        Release(il, lease.lookAtController);
        lease = {};
    }

    void HoldPhotographyLookAt(UnityIl2CppBridge& il, ActorRigLease& lease, void* actor) {
        if (!lookAtControllerType || !lookAtActor || !getDisableLookAtAuto || !setDisableLookAtAuto) return;
        auto* target = lease.lookAtController ? il.gcTarget(lease.lookAtController) : nullptr;
        if (!ActorObjectAlive(il, target)) {
            Release(il, lease.lookAtController);
            target = nullptr;
            const auto now = GetTickCount64();
            if (lease.lookAtSearched && now < lease.nextLookAtSearch) return;
            lease.nextLookAtSearch = now + 2000;
            lease.lookAtSearched = true;
            bool ambiguous{};
            Visit(il, lookAtControllerType, 0, [&](void* controller, void*) {
                if (il.Invoke(lookAtActor, controller) != actor) return;
                ambiguous |= target && target != controller;
                target = controller;
            }, true);
            if (!target || ambiguous) return;
            lease.lookAtAutoDisabled = il.ReadBool(getDisableLookAtAuto, target);
            lease.lookAtController = il.gcNew(target, false);
            if (!lease.lookAtController) return;
        }
        HoldSceneDriver(il, lease.lookAtDriver, target, photoLookAtType);
        if (!il.ReadBool(getDisableLookAtAuto, target)) {
            bool disabled = true;
            void* args[]{&disabled};
            il.InvokeSetter(setDisableLookAtAuto, target, args);
        }
    }

    void PrepareActorRigs(UnityIl2CppBridge& il, const std::array<int, nativeActorSlots>& selected,
                          const ActorSlotSwitches& stagePupils) {
        for (size_t slot = 0; slot < selected.size(); ++slot) {
            auto& lease = actorRigLeases[slot];
            if (lease.id != selected[slot]) ReleaseActorRig(il, lease);
            if (!selected[slot]) continue;
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                return value.id == selected[slot];
            });
            auto* controller = actor != actors.end() && actor->controller ? il.gcTarget(actor->controller) : nullptr;
            if (!ActorObjectAlive(il, controller)) {
                ReleaseActorRig(il, lease);
                continue;
            }
            // The existing actor rig owns its native Swing initialization.
            lease.id = selected[slot];
            if (!stagePupils[slot]) {
                if (lease.effector || lease.eyeCorrectionController || lease.lookAtSearched) ReleaseActorRig(il, lease);
                lease.id = selected[slot];
                continue;
            }
            if (!actorEyeWeight && !photographyGazeEnabledField && !getEyeCorrection) {
                HoldPhotographyLookAt(il, lease, controller);
                continue;
            }
            auto* effector = il.Invoke(getActorEffector, controller);
            if (!effector && actor->animation)
                effector = il.Invoke(getAnimationEffector, il.gcTarget(actor->animation));
            auto* effectorClass = effector ? actorObjectClass(effector) : nullptr;
            const bool hasEyeWeight = effectorClass && actorEyeWeight &&
                actorClassAssignable(actorEyeEffectorClass, effectorClass);
            const bool photographyGaze = effectorClass && photographyGazeEnabledField &&
                actorClassAssignable(photographyGazeClass, effectorClass);
            if ((!hasEyeWeight && !photographyGaze) || !ActorObjectAlive(il, effector)) effector = nullptr;
            if (lease.effector && il.gcTarget(lease.effector) != effector) {
                ReleaseActorRig(il, lease);
                lease.id = selected[slot];
            }
            if (getEyeCorrection && setEyeCorrection) {
                float correction = il.ReadValue<float>(getEyeCorrection, controller, NAN);
                if (std::isfinite(correction)) {
                    if (!lease.eyeCorrectionController) {
                        lease.eyeCorrectionController = il.gcNew(controller, false);
                        lease.eyeCorrectionWeight = correction;
                    }
                    if (lease.eyeCorrectionController && correction != 0.f) {
                        float zero = 0.f;
                        void* args[]{&zero};
                        il.InvokeSetter(setEyeCorrection, controller, args);
                    }
                }
            }
            HoldPhotographyLookAt(il, lease, controller);
            if (!effector) continue;
            float weight = NAN;
            if (hasEyeWeight) readField(effector, actorEyeWeight, &weight);
            if (!photographyGaze && !std::isfinite(weight)) continue;
            bool gazeEnabled = false;
            if (photographyGaze) readField(effector, photographyGazeEnabledField, &gazeEnabled);
            if (!lease.effector) {
                lease.effector = il.gcNew(effector, false);
                if (!lease.effector) continue;
                lease.eyeWeight = weight;
                lease.photographyGazeLeased = photographyGaze;
                lease.photographyGazeEnabled = gazeEnabled;
            }
            HoldSceneDriver(il, lease.gazeDriver, photographyGaze ? effector : nullptr, photographyGazeClass);
            // Also suppress direct writes by scene callbacks outside Behaviour.Update.
            if (gazeEnabled) {
                bool disabled = false;
                writeField(effector, photographyGazeEnabledField, &disabled);
            }
            if (std::isfinite(weight) && weight != 0.f) {
                float zero = 0.f;
                writeField(effector, actorEyeWeight, &zero);
            }
        }
    }

    static Quat ComposeRotation(const Quat& lhs, const Quat& rhs) {
        const auto [x,y,z,w] = lhs;
        const auto [a,b,c,d] = rhs;
        return {w*a+x*d+y*c-z*b, w*b-x*c+y*d+z*a,
                w*c+x*b-y*a+z*d, w*d-x*a-y*b-z*c};
    }

    void RestoreRailLegs(UnityIl2CppBridge& il) {
        for (auto& entry : railLegRotations) {
            if (!entry.bone) continue;
            if (auto* bone = il.gcTarget(entry.bone)) {
                const auto rotation = il.ReadValue<Quat>(railGetLocalRotation, bone);
                if (SamePlacement({}, rotation, {}, entry.applied)) {
                    void* args[]{entry.original.data()};
                    il.InvokeSetter(railSetLocalRotation, bone, args);
                }
            }
            il.gcFree(entry.bone);
            entry = {};
        }
    }

    void ApplyRailLegs(UnityIl2CppBridge& il, int actorId, double seconds, const Vec& alignment) {
        const bool rail = EndlessDanceLateRailShot(seconds);
        const bool stairs = EndlessDanceLateStairShot(seconds);
        if (!endlessDancePlacement || (!rail && !stairs) || !actorId) return;
        const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& a) { return a.id == actorId; });
        if (actor == actors.end() || !actor->root) return;
        auto* animatorClass = il.FindClass("UnityEngine", "Animator");
        auto* gameObjectClass = il.FindClass("UnityEngine", "GameObject");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        if (!animatorClass || !gameObjectClass || !transform) return;
        auto* findAnimator = il.FindMethodWithParams(gameObjectClass, "GetComponentInChildren", 1, "System.Type");
        auto* getBone = il.FindMethodWithParams(animatorClass, "GetBoneTransform", 1, "HumanBodyBones");
        railGetLocalRotation = il.classGetMethod(transform, "get_localRotation", 0);
        railSetLocalRotation = il.classGetMethod(transform, "set_localRotation", 1);
        railSetWorldRotation = il.classGetMethod(transform, "set_rotation", 1);
        if (!findAnimator || !getBone || !railGetLocalRotation || !railSetLocalRotation ||
            !railSetWorldRotation || !getPosition || !getRotation) return;
        auto* animatorType = il.typeGetObject(il.classGetType(animatorClass));
        auto* root = il.gcTarget(actor->root);
        auto* owner = root ? il.Invoke(il.mComponentGetGo, root) : nullptr;
        void* findArgs[]{animatorType};
        auto* animator = owner && animatorType ? il.Invoke(findAnimator, owner, findArgs) : nullptr;
        if (!animator) return;
        auto* quaternion = il.FindClass("UnityEngine", "Quaternion");
        auto* fromTo = quaternion ? il.classGetMethod(quaternion, "FromToRotation", 2) : nullptr;
        const auto rotate = [&](size_t index, void* bone, Quat world) {
            auto* handle = il.gcNew(bone, false);
            if (!handle) return false;
            const auto original = il.ReadValue<Quat>(railGetLocalRotation, bone);
            void* args[]{world.data()};
            if (original != Quat{} && world != Quat{} && il.InvokeSetter(railSetWorldRotation, bone, args)) {
                railLegRotations[index] = {handle, original, il.ReadValue<Quat>(railGetLocalRotation, bone)};
                return true;
            }
            il.gcFree(handle);
            return false;
        };
        const auto face = [&](size_t index, void* bone, Vec from, Vec to) {
            const float fromLength = LegDot(from, from), toLength = LegDot(to, to);
            if (!(fromLength > 0.000001f && toLength > 0.000001f) ||
                !std::isfinite(fromLength) || !std::isfinite(toLength)) return false;
            void* args[]{from.data(), to.data()};
            const auto delta = il.ReadValue<Quat>(fromTo, nullptr, {}, args);
            const auto world = il.ReadValue<Quat>(getRotation, bone);
            return delta != Quat{} && world != Quat{} && rotate(index, bone, ComposeRotation(delta, world));
        };
        constexpr int humanLegBones[2][4]{{1, 3, 5, 19}, {2, 4, 6, 20}};
        for (size_t side = 0; side < 2; ++side) {
            EndlessDanceLeg leg{};
            std::array<void*, 4> bones{};
            for (size_t joint = 0; joint < leg.size(); ++joint) {
                int id = humanLegBones[side][joint];
                void* boneArgs[]{&id};
                auto* bone = il.Invoke(getBone, animator, boneArgs);
                bones[joint] = bone;
                auto& position = leg[joint];
                position = bone ? il.ReadValue<Vec>(getPosition, bone, {NAN, NAN, NAN}) : Vec{NAN, NAN, NAN};
                for (size_t axis = 0; axis < position.size(); ++axis) position[axis] -= alignment[axis];
            }
            const size_t first = side * 3;
            if (rail) {
                const float pitch = EndlessDanceRailPitch(leg);
                if (!bones[0] || pitch == 0.f) continue;
                const auto world = il.ReadValue<Quat>(getRotation, bones[0]);
                if (world != Quat{})
                    rotate(first, bones[0], ComposeRotation(
                        {std::sin(pitch * 0.5f), 0.f, 0.f, std::cos(pitch * 0.5f)}, world));
                continue;
            }
            if (!fromTo || !bones[0] || !bones[1] || !bones[2]) continue;
            const float lift = EndlessDanceStairLift(leg);
            Vec knee{}, ankle{};
            if (lift == 0.f || !EndlessDanceRaisedKnee(leg, lift, knee, ankle)) continue;
            const auto shoeRotation = il.ReadValue<Quat>(getRotation, bones[2]);
            if (shoeRotation == Quat{} ||
                !face(first, bones[0], LegDifference(leg[1], leg[0]), LegDifference(knee, leg[0]))) continue;
            const auto currentKnee = il.ReadValue<Vec>(getPosition, bones[1], {NAN, NAN, NAN});
            const auto currentAnkle = il.ReadValue<Vec>(getPosition, bones[2], {NAN, NAN, NAN});
            if (!face(first + 1, bones[1], LegDifference(currentAnkle, currentKnee), LegDifference(ankle, knee))) {
                auto& entry = railLegRotations[first];
                void* args[]{entry.original.data()};
                if (il.InvokeSetter(railSetLocalRotation, bones[0], args)) {
                    il.gcFree(entry.bone);
                    entry = {};
                }
                continue;
            }
            rotate(first + 2, bones[2], shoeRotation);

        }
    }

    static bool SamePlacement(const Vec& a, const Quat& aq, const Vec& b, const Quat& bq) {
        float distanceSquared = 0.f, dot = 0.f;
        for (size_t i = 0; i < a.size(); ++i) {
            const float delta = a[i] - b[i];
            distanceSquared += delta * delta;
        }
        for (size_t i = 0; i < aq.size(); ++i) dot += aq[i] * bq[i];
        return distanceSquared <= 0.00000001f && std::abs(dot) >= 0.9999999f;
    }

    static bool SameScale(const Vec& a, const Vec& b) {
        return std::abs(a[0] - b[0]) < .00001f &&
            std::abs(a[1] - b[1]) < .00001f && std::abs(a[2] - b[2]) < .00001f;
    }

    static bool FinitePosition(const Vec& v) {
        return std::all_of(v.begin(),v.end(),[](float f){return std::isfinite(f);});
    }

    // A position writer can touch just one channel. Never take an untouched
    // corrected channel as a new native origin. Preserve small additive motion.
    static Vec NativePivotBase(const PlacementLease& lease, Vec current) {
        if (!lease.pivotOwned) return current;
        for (size_t i=0;i<3;++i) {
            const float applied=lease.pivotWritten[i]-lease.pivotBase[i];
            const float residual=current[i]-lease.pivotWritten[i];
            if (std::abs(residual)<.00001f && std::abs(residual)<std::abs(current[i]-lease.pivotBase[i]))
                current[i]=lease.pivotBase[i];
            else if (std::abs(residual)<=.001f && std::abs(residual)<std::abs(applied)*.5f)
                current[i]-=applied;
        }
        return current;
    }

    bool CorrectEngineXZ(UnityIl2CppBridge& il, PlacementLease& lease, void* bone, void* hips) {
        const Vec invalid{NAN,NAN,NAN};
        auto current = il.ReadValue<Vec>(readScalePivot, bone, invalid);
        if (!FinitePosition(current)) return false;
        // The native animation may have replaced our previous local translation.
        auto base = NativePivotBase(lease,current);
        const auto center = il.ReadValue<Vec>(getPosition,bone,invalid);
        const auto pelvis = il.ReadValue<Vec>(getPosition,hips,invalid);
        auto* parent = il.Invoke(proportionGetParent,bone);
        if (!parent || !FinitePosition(center) || !FinitePosition(pelvis)) return false;
        // Both points already include the same placement and previous correction.
        // Remove only the extra horizontal travel introduced by uniform scaling.
        const float delta = 1.f / lease.proportionFactor - 1.f;
        Vec world{(pelvis[0]-center[0])*delta,0.f,(pelvis[2]-center[2])*delta};
        // hkne001: Move is an unscaled sibling of Reference. Use its absolute
        // world trajectory, even if the animation reset only one pivot axis.
        if (suitcaseStage && lease.proportionFactor!=1.f) {
            const auto actor=std::find_if(actors.begin(),actors.end(),[&](const Actor& a){return a.id==lease.id;});
            auto* move=actor!=actors.end() && actor->movementRoot?il.gcTarget(actor->movementRoot):nullptr;
            if (move && ActorObjectAlive(il,move) && il.Invoke(proportionGetParent,move)==parent) {
                const auto mark=il.ReadValue<Vec>(getPosition,move,invalid);
                const auto origin=il.ReadValue<Vec>(getPosition,parent,invalid);
                if (FinitePosition(mark) && FinitePosition(origin)) {
                    for (size_t j:{size_t(0),size_t(2)}) {
                        world[j]=(mark[j]-origin[j])-(pelvis[j]-center[j]);
                        base[j]=0.f;
                    }
                }
            }
        }
        void* vectorArgs[]{world.data()};
        auto local = il.ReadValue<Vec>(inverseLayoutVector,parent,invalid,vectorArgs);
        Vec next = base;
        for (size_t j=0;j<3;++j) next[j]+=local[j];
        if (!FinitePosition(next)) return false;
        void* args[]{next.data()};
        if (!SameScale(current,next) && !il.InvokeSetter(writeScalePivot,bone,args)) return false;
        lease.pivotBase=base;
        lease.pivotWritten=next;
        lease.pivotOwned=!SameScale(base,next);
        lease.proportionPlacementOffset=world;
        return true;
    }

    bool RestoreActorProportion(UnityIl2CppBridge& il, PlacementLease& lease) {
        auto* bone = lease.proportionBone ? il.gcTarget(lease.proportionBone) : nullptr;
        bool restored = false;
        if (bone && ActorObjectAlive(il, bone)) {
            if (lease.pivotOwned) {
                const auto live=il.ReadValue<Vec>(readScalePivot,bone,{NAN,NAN,NAN});
                auto base=NativePivotBase(lease,live);
                if (FinitePosition(base) && !SameScale(live,base)) {
                    void* args[]{base.data()};
                    il.InvokeSetter(writeScalePivot,bone,args);
                }
            }
            const auto current = il.ReadValue<Vec>(getBoneLocalScale, bone, {NAN, NAN, NAN});
            if (SameScale(current, lease.writtenBoneScale) && !SameScale(current, lease.originalBoneScale)) {
                void* args[]{lease.originalBoneScale.data()};
                restored = il.InvokeSetter(setBoneLocalScale, bone, args);
            }
        }
        lease.pivotOwned=false;
        lease.lateOverrides=0;
        Release(il, lease.proportionBone);
        lease.proportionFactor = 1.f;
        return restored;
    }

    void ApplyActorProportion(UnityIl2CppBridge& il, const Actor& actor, const ActorProportion& proportion, float weight,
                              const Quat& placementRotation, PlacementLease& lease, float manualFactor = 0.f) {
        lease.proportionPlacementOffset = {};
        auto* hips = actor.seatPelvis ? il.gcTarget(actor.seatPelvis) : nullptr;
        auto* bone = hips && proportionGetParent ? il.Invoke(proportionGetParent, hips) : nullptr;
        // Scale above Hips so both the animated translation and the rig share the same factor.
        // Keep this inside the body hierarchy, below the actor's stage placement root.
        if (weight <= 0.f || !bone || bone == il.gcTarget(actor.root) ||
            !getBoneLocalScale || !getBoneWorldScale || !setBoneLocalScale) {
            RestoreActorProportion(il, lease);
            return;
        }
        if (lease.proportionBone && il.gcTarget(lease.proportionBone) != bone)
            RestoreActorProportion(il, lease);
        const auto local = il.ReadValue<Vec>(getBoneLocalScale, bone, {NAN, NAN, NAN});
        const auto world = il.ReadValue<Vec>(getBoneWorldScale, hips, {NAN, NAN, NAN});
        const auto [lo, hi] = std::minmax_element(world.begin(), world.end());
        if (!(std::isfinite(*lo) && std::isfinite(*hi) && *lo > 0.f && *hi <= *lo * 1.02f) ||
            !std::all_of(local.begin(), local.end(), [](float value) { return std::isfinite(value) && value > 0.f; })) {
            RestoreActorProportion(il, lease);
            return;
        }
        const bool ownsCurrent = lease.proportionBone && SameScale(local, lease.writtenBoneScale);
        const float inheritedFactor = ownsCurrent ? lease.proportionFactor : 1.f;
        const float worldScale = (world[0] + world[1] + world[2]) / (3.f * inheritedFactor);
        float factor = manualFactor > 0.f ? manualFactor : proportion.Factor(actor.humanScale, worldScale, weight);
        // Numerical noise in lossyScale must not invalidate the skinned pose
        // between the shadow and colour samples.
        if (engineLive && !manualFactor && ownsCurrent && factor!=1.f && lease.proportionFactor!=1.f &&
            std::abs(factor-lease.proportionFactor)<.00005f) factor=lease.proportionFactor;
        if (!lease.proportionBone) lease.proportionBone = il.gcNew(bone, false);
        if (!lease.proportionBone) return;
        if (!ownsCurrent) {
            lease.originalBoneScale = lease.writtenBoneScale = local;
            lease.proportionFactor = 1.f;
        }
        // Preserve the authored X/Z through the Stage placement, leaving Hips owned by the Animator.
        const Vec invalid{NAN, NAN, NAN};
        const bool scaleOnly = engineLive && !lease.root;
        const auto originalWorld = scaleOnly ? invalid : il.ReadValue<Vec>(getPosition, hips, invalid);
        auto next = lease.originalBoneScale;
        for (auto& value : next) value *= factor;
        void* args[]{next.data()};
        if (scaleOnly) {
            // Transform only. The Live director owns translation, rotation, IK and swing.
            if (!SameScale(local, next) && !il.InvokeSetter(setBoneLocalScale, bone, args)) {
                RestoreActorProportion(il, lease);
                return;
            }
            lease.writtenBoneScale = next;
            lease.proportionFactor = factor;
            if ((!SameScale(local, next) && !SameScale(il.ReadValue<Vec>(getBoneLocalScale, bone, invalid), next)) ||
                ((factor != 1.f || lease.pivotOwned) && !CorrectEngineXZ(il,lease,bone,hips)))
                RestoreActorProportion(il, lease);
            return;
        }
        if (SameScale(local, next) || il.InvokeSetter(setBoneLocalScale, bone, args)) {
            lease.writtenBoneScale = next;
            lease.proportionFactor = factor;
            if (factor == 1.f) return;
            const auto scaledWorld = il.ReadValue<Vec>(getPosition, hips, invalid);
            const auto sampledRotation = il.ReadValue<Quat>(getRotation, il.gcTarget(lease.root));
            if (sampledRotation == Quat{}) return;
            const auto [x, y, z, w] = sampledRotation;
            const auto toPlacement = ComposeRotation(placementRotation, {-x, -y, -z, w});
            const auto [rx, ry, rz, rw] = toPlacement;
            const Quat sampledOffset{originalWorld[0] - scaledWorld[0],
                originalWorld[1] - scaledWorld[1], originalWorld[2] - scaledWorld[2], 0.f};
            const auto offset = ComposeRotation(ComposeRotation(toPlacement, sampledOffset), {-rx, -ry, -rz, rw});
            if (std::isfinite(offset[0]) && std::isfinite(offset[2]))
                lease.proportionPlacementOffset = {offset[0], 0.f, offset[2]};
        }
    }

    void RestoreProportionIk(UnityIl2CppBridge& il, PlacementLease& lease, bool release = false) {
        for (auto& limb : lease.ik) {
            for (size_t i = 0; i < limb.bones.size(); ++i) {
                auto* bone = limb.bones[i] ? il.gcTarget(limb.bones[i]) : nullptr;
                if (limb.written[i] != Quat{} && ActorObjectAlive(il, bone) &&
                    il.ReadValue<Quat>(ikGetLocalRotation, bone) == limb.written[i]) {
                    void* args[]{limb.original[i].data()};
                    il.InvokeSetter(ikSetLocalRotation, bone, args);
                }
                if (release) Release(il, limb.bones[i]);
            }
            limb.written = {};
            limb.weight = 0.f;
            if (release) Release(il, limb.goal);
        }
    }

    void ResolveProportionIk(UnityIl2CppBridge& il, void* root, PlacementLease& lease) {
        lease.searchedIk = true;
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* animatorClass = il.FindClass("UnityEngine", "Animator");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* quaternion = il.FindClass("UnityEngine", "Quaternion");
        if (!transform || !animatorClass || !go || !quaternion) return;
        ikGetLocalRotation = il.classGetMethod(transform, "get_localRotation", 0);
        ikSetLocalRotation = il.classGetMethod(transform, "set_localRotation", 1);
        ikSetWorldRotation = il.classGetMethod(transform, "set_rotation", 1);
        ikRotationFromTo = il.classGetMethod(quaternion, "FromToRotation", 2);
        auto* findAnimator = il.FindMethodWithParams(go, "GetComponentInChildren", 2, "System.Type", "Boolean");
        auto* findTransforms = il.FindMethodWithParams(go, "GetComponentsInChildren", 2, "System.Type", "Boolean");
        auto* getBone = il.FindMethodWithParams(animatorClass, "GetBoneTransform", 1, "HumanBodyBones");
        auto* isHuman = il.classGetMethod(animatorClass, "get_isHuman", 0);
        if (!findAnimator || !findTransforms || !getBone || !isHuman || !ikGetLocalRotation ||
            !ikSetLocalRotation || !ikSetWorldRotation || !ikRotationFromTo) return;
        auto* owner = il.Invoke(il.mComponentGetGo, root);
        bool inactive = false;
        void* animatorArgs[]{il.typeGetObject(il.classGetType(animatorClass)), &inactive};
        auto* animator = owner && animatorArgs[0] ? il.Invoke(findAnimator, owner, animatorArgs) : nullptr;
        if (!animator || !il.ReadBool(isHuman, animator)) return;
        inactive = true;
        void* transformArgs[]{il.typeGetObject(il.classGetType(transform)), &inactive};
        auto* array = transformArgs[0] ? il.Invoke(findTransforms, owner, transformArgs) : nullptr;
        auto* pin = array ? il.gcNew(array, true) : nullptr;
        if (!pin) return;
        constexpr std::array<std::wstring_view, 4> names{
            L"IKGoal_LeftHand", L"IKGoal_RightHand", L"IKGoal_LeftFoot", L"IKGoal_RightFoot"};
        constexpr int humanBones[4][3]{{13, 15, 17}, {14, 16, 18}, {1, 3, 5}, {2, 4, 6}};
        std::array<void*, 4> goals{};
        std::array<bool, 4> ambiguous{};
        auto** items = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
        for (size_t i = 0, count = il.arrayLength(array); i < count; ++i) {
            auto* node = items[i];
            if (!node) continue;
            const auto name = Name(il, node);
            const auto it = std::find(names.begin(), names.end(), name);
            if (it == names.end()) continue;
            auto* parent = il.Invoke(proportionGetParent, node);
            if (!parent || Name(il, parent) != L"Root_Body") continue;
            const auto index = static_cast<size_t>(it - names.begin());
            ambiguous[index] |= goals[index] != nullptr;
            goals[index] = node;
        }
        for (size_t i = 0; i < goals.size(); ++i) {
            if (!goals[i] || ambiguous[i]) continue;
            auto& limb = lease.ik[i];
            limb.goal = il.gcNew(goals[i], false);
            for (size_t j = 0; j < limb.bones.size(); ++j) {
                int id = humanBones[i][j];
                void* args[]{&id};
                if (auto* bone = il.Invoke(getBone, animator, args)) limb.bones[j] = il.gcNew(bone, false);
            }
        }
        il.gcFree(pin);
    }

    void CaptureProportionIk(UnityIl2CppBridge& il, void* root, PlacementLease& lease) {
        if (!lease.searchedIk) ResolveProportionIk(il, root, lease);
        for (auto& limb : lease.ik) {
            limb.weight = 0.f;
            auto* goal = limb.goal ? il.gcTarget(limb.goal) : nullptr;
            auto* end = limb.bones[2] ? il.gcTarget(limb.bones[2]) : nullptr;
            if (!ActorObjectAlive(il, goal) || !ActorObjectAlive(il, end)) continue;
            // These goal scales carry authored IK channels, not geometric scale.
            const auto control = il.ReadValue<Vec>(getBoneLocalScale, goal, {NAN, NAN, NAN});
            if (!(control[0] > 0.f && control[0] <= 1.001f)) continue;
            limb.endpoint = il.ReadValue<Vec>(getPosition, end, {NAN, NAN, NAN});
            limb.rotation = il.ReadValue<Quat>(getRotation, end);
            if (limb.rotation != Quat{} &&
                std::all_of(limb.endpoint.begin(), limb.endpoint.end(), [](float v) { return std::isfinite(v); }))
                limb.weight = std::min(control[0], 1.f);
        }
    }

    void ApplyProportionIk(UnityIl2CppBridge& il, PlacementLease& lease, const Vec& translation, const Quat& turn,
                           const Vec& sampledRoot) {
        if (lease.proportionFactor == 1.f || turn == Quat{}) return;
        for (auto& limb : lease.ik) {
            if (!(limb.weight > 0.f)) continue;
            std::array<void*, 3> bones{};
            EndlessDanceLeg joints{};
            for (size_t i = 0; i < bones.size(); ++i) {
                bones[i] = limb.bones[i] ? il.gcTarget(limb.bones[i]) : nullptr;
                if (!ActorObjectAlive(il, bones[i])) {
                    bones[i] = nullptr;
                    break;
                }
                joints[i] = il.ReadValue<Vec>(getPosition, bones[i], {NAN, NAN, NAN});
                limb.original[i] = il.ReadValue<Quat>(ikGetLocalRotation, bones[i]);
            }
            if (!bones[2] || std::find(limb.original.begin(), limb.original.end(), Quat{}) != limb.original.end()) continue;
            const auto relative = LegDifference(limb.endpoint, sampledRoot);
            const auto [x, y, z, w] = turn;
            const auto rotated = ComposeRotation(ComposeRotation(turn, {relative[0], relative[1], relative[2], 0.f}),
                                                  {-x, -y, -z, w});
            Vec end{};
            for (size_t axis = 0; axis < end.size(); ++axis)
                end[axis] = std::lerp(joints[2][axis], translation[axis] + rotated[axis], limb.weight);
            Vec bend{};
            if (!SolveTwoBoneBend(joints, end, bend)) continue;
            const auto rotate = [&](size_t index, Quat rotation) {
                void* args[]{rotation.data()};
                return rotation != Quat{} && il.InvokeSetter(ikSetWorldRotation, bones[index], args);
            };
            const auto aim = [&](size_t index, Vec from, Vec to) {
                if (!(LegDot(from, from) > 1e-6f && LegDot(to, to) > 1e-6f)) return false;
                void* args[]{from.data(), to.data()};
                const auto delta = il.ReadValue<Quat>(ikRotationFromTo, nullptr, {}, args);
                const auto world = il.ReadValue<Quat>(getRotation, bones[index]);
                return delta != Quat{} && world != Quat{} && rotate(index, ComposeRotation(delta, world));
            };
            if (!aim(0, LegDifference(joints[1], joints[0]), LegDifference(bend, joints[0]))) continue;
            const auto middle = il.ReadValue<Vec>(getPosition, bones[1], {NAN, NAN, NAN});
            const auto tip = il.ReadValue<Vec>(getPosition, bones[2], {NAN, NAN, NAN});
            if (!aim(1, LegDifference(tip, middle), LegDifference(end, middle)) ||
                !rotate(2, ComposeRotation(turn, limb.rotation))) {
                for (size_t i = 0; i < bones.size(); ++i) {
                    void* args[]{limb.original[i].data()};
                    il.InvokeSetter(ikSetLocalRotation, bones[i], args);
                }
                continue;
            }
            for (size_t i = 0; i < bones.size(); ++i)
                limb.written[i] = il.ReadValue<Quat>(ikGetLocalRotation, bones[i]);
        }
    }

    void ReleasePlacement(UnityIl2CppBridge& il, PlacementLease& lease, bool resetPhysics = true) {
        auto* root = lease.root ? il.gcTarget(lease.root) : nullptr;
        RestoreProportionIk(il, lease, true);
        bool changed = RestoreActorProportion(il, lease);
        if (lease.hasLastPosition && ActorObjectAlive(il, root)) {
            const auto position = il.ReadValue<Vec>(getPosition, root, {NAN, NAN, NAN});
            const auto rotation = il.ReadValue<Quat>(getRotation, root);
            if (SamePlacement(position, rotation, lease.lastPosition, lease.lastRotation) &&
                !SamePlacement(position, rotation, lease.position, lease.rotation)) {
                void* pose[]{lease.position.data(), lease.rotation.data()};
                changed |= il.InvokeSetter(setPose, root, pose);
            }
        }
        if (changed && resetPhysics && root) {
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                return value.id == lease.id && value.actorsAdded && value.root && il.gcTarget(value.root) == root;
            });
            if (actor != actors.end()) ResetActorPhysics(il, *actor);
        }
        Release(il, lease.root);
        lease = {};
    }

    void ApplyPlacement(UnityIl2CppBridge& il, const std::array<int, nativeActorSlots>& selected, double seconds,
                        const std::array<PerformerPlacement, nativeActorSlots>& settings, const Vec& alignment,
                        bool beforeSample, bool firstSample, PlacementLeases* incomingLeases = nullptr,
                        bool physicsPrepared = false) {
        auto& leases = incomingLeases ? *incomingLeases : placementLeases;
        const auto proportionForSlot = [&](size_t slot) {
            return !engineLive && actorProportionEnabled[slot] && ActorProportionReady(slot);
        };
        const auto wanted = [&](size_t slot) {
            const auto& setting = settings[slot];
            return selected[slot] && (proportionForSlot(slot) || (setting.followLayout && layout.Has(slot)) ||
                setting.offset != Vec{} || setting.yaw != 0);
        };
        for (size_t slot = 0; slot < selected.size(); ++slot) {
            auto& lease = leases[slot];
            if (!wanted(slot) || lease.id != selected[slot]) ReleasePlacement(il, lease);
        }
        if (!PlacementReady()) return;
        for (size_t slot = 0; slot < selected.size(); ++slot) {
            if (!wanted(slot)) continue;
            auto& lease = leases[slot];
            const auto& setting = settings[slot];
            const bool follow = setting.followLayout && layout.Has(slot);
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& v) { return v.id == selected[slot]; });
            if (actor == actors.end() || !actor->root) continue;
            const float proportionWeight = proportionForSlot(slot) ? actorProportion.Weight(seconds) : 0.f;
            if (beforeSample && !firstSample && !actor->actorsAdded &&
                proportionWeight == 0.f && !lease.proportionBone) continue;
            auto* root = il.gcTarget(actor->root);
            void* aliveArgs[]{root};
            if (!root || !il.ReadValue<bool>(objectAlive, nullptr, false, aliveArgs)) continue;
            if (lease.root && il.gcTarget(lease.root) != root) ReleasePlacement(il, lease);
            if (!lease.root) {
                const auto rotation = il.ReadValue<Quat>(getRotation, root);
                const auto position = il.ReadValue<Vec>(getPosition, root, {NAN, NAN, NAN});
                if (!std::all_of(position.begin(), position.end(), [](float v) { return std::isfinite(v); }) ||
                    rotation == Quat{}) continue;
                auto* handle = il.gcNew(root, false);
                if (!handle) continue;
                lease = {selected[slot], handle, position, rotation};
            }
            // Sample Humanoid motion at its original rig scale, then normalize the output.
            if (beforeSample) {
                RestoreProportionIk(il, lease);
                RestoreActorProportion(il, lease);
                if (proportionWeight <= 0.f) lease.proportionPlacementOffset = {};
            }
            auto position = lease.position;
            auto rotation = lease.rotation;
            Vec angles{0, setting.yaw, 0};
            if (follow) {
                const auto values = layout.Sample(slot, seconds);
                for (size_t axis = 0; axis < 3; ++axis) {
                    position[axis] = values[axis] + alignment[axis];
                    angles[axis] += values[3 + axis];
                }
            }
            if (follow || setting.yaw != 0) {
                void* args[]{angles.data()};
                const auto adjustment = il.ReadValue<Quat>(eulerMethod, nullptr, {}, args);
                if (adjustment == Quat{}) continue;
                if (follow) rotation = adjustment;
                else {
                    rotation = ComposeRotation(adjustment, lease.rotation);
                }
            }
            const auto sampledRoot = il.ReadValue<Vec>(getPosition, root, {NAN, NAN, NAN});
            const auto sampledRotation = il.ReadValue<Quat>(getRotation, root);
            if (!beforeSample) {
                if (!incomingLeases && proportionWeight > 0.f) CaptureProportionIk(il, root, lease);
                auto proportion = actorProportion;
                if (slot < unitProportionScales.size() && unitProportionScales[slot] > 0.f)
                    proportion.referenceScale = unitProportionScales[slot];
                ApplyActorProportion(il, *actor, proportion, proportionWeight, rotation, lease);
            }
            Vec unscaledPosition{};
            for (size_t axis = 0; axis < 3; ++axis) {
                unscaledPosition[axis] = position[axis] + setting.offset[axis];
                // The X/Z correction belongs to the scaled display pose. Reusing it
                // after restoring rig scale moves every joint by the previous
                // frame's correction, including the very first step after a seek.
                position[axis] = beforeSample ? unscaledPosition[axis]
                    : unscaledPosition[axis] + lease.proportionPlacementOffset[axis];
            }
            if (!std::all_of(position.begin(), position.end(), [](float v) { return std::isfinite(v); })) continue;
            const auto currentPosition = il.ReadValue<Vec>(getPosition, root, {NAN, NAN, NAN});
            const auto currentRotation = il.ReadValue<Quat>(getRotation, root);
            if (!SamePlacement(currentPosition, currentRotation, position, rotation)) {
                void* args[]{position.data(), rotation.data()};
                if (!il.InvokeSetter(setPose, root, args)) continue;
            }
            if (!beforeSample) {
                const auto& physicsPosition = unscaledPosition;
                if (!incomingLeases && sampledRotation != Quat{} && lease.proportionFactor != 1.f) {
                    const auto [x, y, z, w] = sampledRotation;
                    ApplyProportionIk(il, lease, unscaledPosition, ComposeRotation(rotation, {-x, -y, -z, w}), sampledRoot);
                }
                if (!incomingLeases && !physicsPrepared && actor->animation &&
                    actorPhysicsHandoffs[slot] == PhysicsHandoff::Initialized) {
                    bool teleported = firstSample;
                    if (!teleported && lease.hasLastPosition) {
                        const float dx = physicsPosition[0] - lease.lastPhysicsPosition[0];
                        const float dy = physicsPosition[1] - lease.lastPhysicsPosition[1];
                        const float dz = physicsPosition[2] - lease.lastPhysicsPosition[2];
                        teleported = (dx * dx + dy * dy + dz * dz) > 2.25f;
                    }
                    if (teleported) actorPhysicsHandoffs[slot] = PhysicsHandoff::Pending;
                }
                // Keep the rendered position for ownership checks in ReleasePlacement.
                lease.lastPosition = position;
                lease.lastPhysicsPosition = physicsPosition;
                lease.lastRotation = rotation;
                lease.hasLastPosition = true;
            }
        }
    }

    void CancelPhotographyPreparation(UnityIl2CppBridge& il) {
        if (preparingCast == std::array<int, nativeActorSlots>{}) return;
        for (auto& lease : preparingPlacements) ReleasePlacement(il, lease);
        for (auto& settling : settlingPhotography) settling.Clear(il);
        preparingCast = {};
        photographyPlayback.ReleaseUnselected(il, bound);
    }

    // Emit only on a cast transition or a failed operation. Never sample graphs on steady ticks.
    void CastEvent(const char* phase, size_t slot, int id, const std::string& detail = {}) const {
        if (engineLive || !actorReturnLog.write) return;
        const auto msg = std::string("[GakuStage][PhotoCast] phase=") + phase +
            " slot=" + std::to_string(slot) + " actor=" + std::to_string(id) + detail;
        actorReturnLog.write(actorReturnLog.context, GAKU_LOG_INFO, msg.c_str());
    }

    PhotographyPreparation PreparePhotographyPlacement(UnityIl2CppBridge& il,
            const std::array<int, nativeActorSlots>& incoming, double seconds,
            const std::array<PerformerPlacement, nativeActorSlots>& settings, const Vec& alignment) {
        if (incoming != preparingCast || settings != preparingSettings || alignment != preparingAlignment)
            CancelPhotographyPreparation(il);
        if (incoming == std::array<int, nativeActorSlots>{}) return PhotographyPreparation::Ready;

        if (preparingCast == std::array<int, nativeActorSlots>{}) {
            preparingCast = incoming;
            preparingSettings = settings;
            preparingAlignment = alignment;
            for (size_t slot = 0; slot < incoming.size(); ++slot) {
                if (!incoming[slot]) continue;
                const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                    return value.id == incoming[slot];
                });
                auto* player = actor != actors.end() && actor->player ? il.gcTarget(actor->player) : nullptr;
                auto* root = actor != actors.end() && actor->root ? il.gcTarget(actor->root) : nullptr;
                const bool playing = root && StagePhotographyPlayback::IsPlaying(il, player);
                int activeBones = -1;
                const bool captured = playing && settlingPhotography[slot].Capture(il, root, &activeBones);
                CastEvent(!root ? "root_missing" : !playing ? "player_unavailable" :
                    !captured ? "physics_capture_failed" : "physics_captured", slot, incoming[slot],
                    " activeBones=" + std::to_string(activeBones) + StagePhotographyPlayback::DescribeGraph(il,player));
                if (!captured) {
                    swingOriginStatus = "photography_physics_unavailable";
                    return PhotographyPreparation::Failed;
                }
                photographyPlayback.Remember(il, actor->id, player, root);
            }
            // Use the same placement calculation as the final Live sample.
            // A slot with authored placement disabled is already at its
            // requested photography origin.
            ApplyPlacement(il, incoming, seconds, settings, alignment, false, true, &preparingPlacements);
            for (size_t slot = 0; slot < incoming.size(); ++slot) {
                if (!incoming[slot]) continue;
                const auto& setting = settings[slot];
                const bool moves = (setting.followLayout && layout.Has(slot)) ||
                    setting.offset != Vec{} || setting.yaw != 0;
                CastEvent("placement", slot, incoming[slot], " required=" + std::to_string(moves) +
                    " ready=" + std::to_string(PlacementReady()) + " layout=" + std::to_string(layout.Has(slot)) +
                    " applied=" + std::to_string(preparingPlacements[slot].hasLastPosition));
                if (moves && !preparingPlacements[slot].hasLastPosition) {
                    swingOriginStatus = "photography_placement_unavailable";
                    return PhotographyPreparation::Failed;
                }
            }
            photographyDeadline = GetTickCount64() + 2400;
            swingOriginStatus = "settling_in_photography";
            return PhotographyPreparation::Waiting;
        }

        bool stable = true;
        const int frame = il.ReadValue<int>(faceProbeFrame, nullptr, -1);
        for (size_t slot = 0; slot < incoming.size(); ++slot) {
            if (!incoming[slot]) continue;
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                return value.id == incoming[slot];
            });
            auto* player = actor != actors.end() && actor->player ? il.gcTarget(actor->player) : nullptr;
            if (!player || !StagePhotographyPlayback::IsPlaying(il, player)) {
                CastEvent("settle_player_lost",slot,incoming[slot],StagePhotographyPlayback::DescribeGraph(il,player));
                swingOriginStatus = "photography_physics_unavailable";
                return PhotographyPreparation::Failed;
            }
            stable &= settlingPhotography[slot].Sample(il, frame);
        }
        if (!stable) {
            if (GetTickCount64() < photographyDeadline) return PhotographyPreparation::Waiting;
            for (size_t i=0; i<incoming.size(); ++i) if (incoming[i])
                CastEvent("settle_timeout",i,incoming[i]," frame=" + std::to_string(frame) +
                    " stableFrames=" + std::to_string(settlingPhotography[i].StableFrames()));
            swingOriginStatus = "photography_settle_timeout";
            return PhotographyPreparation::Failed;
        }

        for (size_t slot = 0; slot < incoming.size(); ++slot) {
            if (incoming[slot]) CastEvent("settled",slot,incoming[slot]);
            settlingPhotography[slot].Clear(il);
            if (!preparingPlacements[slot].root) continue;
            ReleasePlacement(il, placementLeases[slot]);
            placementLeases[slot] = std::exchange(preparingPlacements[slot], {});
        }
        preparingCast = {};
        swingOriginStatus = "photography_placement_settled";
        return PhotographyPreparation::Ready;
    }

    void ClearLiveFace(UnityIl2CppBridge& il, LiveFace& face) {
        if (auto* model = face.model ? il.gcTarget(face.model) : nullptr) {
            if (ActorObjectAlive(il, model)) {
                for (const auto& weight : face.weights)
                    if (std::abs(headHold.ReadFaceWeight(il, model, weight.index) - weight.sampled) <= 0.001f)
                        headHold.ApplyFaceWeight(il, model, weight.index, weight.saved);
            }
            il.gcFree(face.model);
        }
        face = {};
    }

    // all-008: eye_014 retracts the irises. The jsna variant has an
    // authored reaction with visible pupils. Keep the vocalist's brows and lips.
    static void AdaptSpecialEyes(LiveFace& face, double seconds) {
        const auto* alt = face.alternateEyes;
        if (!alt) return;
        const auto& weights = face.weights;
        auto eye = std::lower_bound(weights.begin(), weights.end(), 33,
            [](const auto& w,int index){ return w.index < index; });
        if (eye == weights.end() || eye->index != 33 || !(eye->sampled > 0.f)) return;
        const float blend = std::clamp(eye->sampled * .01f, 0.f, 1.f);
        auto curve = std::lower_bound(alt->begin(), alt->end(), 20,
            [](const auto& c,int index){ return c.first < index; });
        if (alt->end()-curve < 21 || curve->first != 20 || curve[20].first != 40 ||
            curve[13].second.Sample(seconds) != 0.f) return;
        for (auto& w : face.weights) {
            if (w.index > 40) break;
            if (w.index < 20) continue;
            const float target = curve[w.index-20].second.Sample(seconds);
            if (std::isfinite(target)) w.sampled = w.index == 33 ? 0.f :
                w.sampled + blend * (target - w.sampled);
        }
    }

    void UpdateLiveFaces(UnityIl2CppBridge& il, double seconds) {
        for (size_t slot = 0; slot < liveFaces.size(); ++slot) {
            auto& face = liveFaces[slot];
            const auto* curves = actorFaceVariants.ActiveFace(slot);
            // Engine clips already own their faces. Only supply a separately authored vocal track.
            if (engineLive && (boundFaces[slot] != L"auto" ||
                !actorFaceVariants.WeightsOnly(slot, boundVocalFaces[slot]))) curves = nullptr;
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& a) {
                return a.id == bound[slot] && a.root;
            });
            if (!curves || actor == actors.end()) {
                ClearLiveFace(il, face);
                continue;
            }
            if (!face.model || face.actor != actor->id || face.curves != curves) {
                ClearLiveFace(il, face);
                auto* model = headHold.FindFaceModel(il, il.gcTarget(actor->root));
                if (const int count = headHold.FaceWeightCount(il, model); count > 0) {
                    face.model = il.gcNew(model, false);
                    if (!face.model) continue;
                    face.actor = actor->id;
                    face.curves = curves;
                    if (all008Face && selectedFaces[slot] == L"auto") {
                        const auto code = ActorCharacterCode(actor->id);
                        if (code.size() == 4 && !actorFaceVariants.FaceFor(slot, std::wstring(code.begin(),code.end())))
                            face.alternateEyes = actorFaceVariants.FaceFor(slot,L"jsna");
                    }
                    for (const auto& [index, curve] : *curves) {
                        const float saved = index < count ? headHold.ReadFaceWeight(il, model, index) : NAN;
                        if (std::isfinite(saved)) face.weights.push_back({index, saved, saved});
                    }
                }
            }
            const auto* begin = curves->data();
            const auto* end = begin + curves->size();
            for (auto& weight : face.weights) {
                begin = std::lower_bound(begin, end, weight.index,
                    [](const auto& curve, int index) { return curve.first < index; });
                weight.sampled = begin->second.Sample(seconds);
            }
            if (selectedFaces[slot] == L"auto") AdaptSpecialEyes(face, seconds);
        }
    }

    void ApplyLiveFaces(UnityIl2CppBridge& il, int actor = 0) {
        for (const auto& face : liveFaces) {
            if (!face.model || (actor && actor != face.actor)) continue;
            auto* model = il.gcTarget(face.model);
            if (!ActorObjectAlive(il, model)) continue;
            for (const auto& weight : face.weights)
                if (std::isfinite(weight.sampled))
                    headHold.ApplyFaceWeight(il, model, weight.index, weight.sampled);
        }
    }

    void UpdateVirtualActorEffect(UnityIl2CppBridge& il) {
        virtualActorEffectDirty = false;
        if (!virtualActorEffectEnabled || !useVirtualActorEffect) {
            virtualActorEffect.Restore(il);
            return;
        }
        const auto actor = std::find_if(actors.begin(), actors.end(),
            [&](const Actor& value) { return bindingValid && bound[1] && value.id == bound[1]; });
        virtualActorEffect.Apply(il, actor != actors.end() && actor->root ? il.gcTarget(actor->root) : nullptr);
    }

    void RestoreStageActorIk(UnityIl2CppBridge& il) {
        for (auto& handle : stageIkControllers) {
            if (auto* controller = handle ? il.gcTarget(handle) : nullptr)
                il.InvokeSetter(resetStageIk, controller, nullptr);
            Release(il, handle);
        }
    }

    void BindStageActorIk(UnityIl2CppBridge& il, const std::array<int, nativeActorSlots>& selected) {
        if (!unit005ActorIk || !setupStageIk || !resetStageIk) return;
        constexpr auto originalCast = std::array<std::string_view, 2>{"kllj", "ssmk"};
        for (size_t slot = 0; slot < originalCast.size(); ++slot) {
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                return value.id == selected[slot];
            });
            if (actor == actors.end() || actor->character.empty() || actor->character == originalCast[slot] ||
                !actor->controller) continue;
            auto* controller = il.gcTarget(actor->controller);
            auto*& handle = stageIkControllers[slot];
            handle = controller ? il.gcNew(controller, false) : nullptr;
            if (handle && !il.InvokeSetter(setupStageIk, controller, nullptr)) Release(il, handle);
        }
    }

    // A custom offset is a child of the authored slot, not a per-frame
    // rewrite of the actor root. Unity inherits all subsequent layout motion.
    struct EngineMark {
        void* handle{};
        void* destroy{};
        std::optional<Vec> origin;
        void Clear(UnityIl2CppBridge& il) {
            if (!handle) { origin.reset(); return; }
            if (auto* go = il.gcTarget(handle)) {
                void* args[]{go};
                il.Invoke(destroy, nullptr, args);
            }
            il.gcFree(handle);
            *this = {};
        }
        void* Update(UnityIl2CppBridge& il, void* parent, Vec offset, float yaw, void* euler) {
            auto* goClass = il.FindClass("UnityEngine", "GameObject");
            auto* object = il.FindClass("UnityEngine", "Object");
            auto* tr = il.FindClass("UnityEngine", "Transform");
            if (!goClass || !object || !tr || !euler) return nullptr;
            auto* get = il.classGetMethod(goClass, "get_transform", 0);
            auto* setParent = il.FindMethodWithParams(tr, "SetParent", 2, "Transform", "Boolean");
            auto* setPosition = il.classGetMethod(tr, "set_localPosition", 1);
            auto* setRotation = il.classGetMethod(tr, "set_localRotation", 1);
            if (!get || !setParent || !setPosition || !setRotation) return nullptr;
            if (!handle) {
                auto* ctor = il.FindMethodWithParams(goClass, ".ctor", 1, "String");
                destroy = il.FindMethodWithParams(object, "Destroy", 1, "UnityEngine.Object");
                auto alloc = reinterpret_cast<void*(*)(void*)>(
                    GetProcAddress(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_object_new"));
                if (!ctor || !destroy || !alloc) return nullptr;
                void* name[]{il.stringNew("StageSlotOffset")};
                auto* go = alloc(goClass);
                if (!go || !il.InvokeSetter(ctor,go,name)) return nullptr;
                handle = il.gcNew(go,false);
                if (!handle) {
                    void* args[]{go};
                    il.Invoke(destroy,nullptr,args);
                    return nullptr;
                }
            }
            auto* transform = il.Invoke(get, il.gcTarget(handle));
            bool world = false;
            void* attach[]{parent,&world};
            Vec angles{0,yaw,0};
            void* axis[]{angles.data()};
            auto q = il.ReadValue<Quat>(euler,nullptr,{},axis);
            void* pos[]{offset.data()};
            void* rot[]{q.data()};
            return transform && q!=Quat{} && il.InvokeSetter(setParent,transform,attach) &&
                il.InvokeSetter(setPosition,transform,pos) && il.InvokeSetter(setRotation,transform,rot)
                ? transform : nullptr;
        }
    };
    std::array<EngineMark,nativeActorSlots> engineMarks{};

    void BindEngineLive(UnityIl2CppBridge& il, void* directorClass, int scene) {
        engineTransport.Resolve(il, directorClass);
        engineTransport.ResolveRate(il, directorClass);
        engineCamera = engineTransport;
        auto* object = il.FindClass("UnityEngine", "GameObject");
        auto* layoutClass = il.FindClass("Campus.Common", "CampusActorLayout");
        auto* actorClass = il.FindClass("Campus.Common", "CampusActorController");
        engineLayoutSetter = actorClass ? il.FindMethodWithParams(actorClass, "SetActorLayout", 1, "UnityEngine.Transform") : nullptr;
        auto* transforms = layoutClass ? il.classGetMethod(layoutClass, "GetDataTransforms", 0) : nullptr;
        auto* activate = object ? il.classGetMethod(object, "SetActive", 1) : nullptr;
        // Preparation leaves ActorLayout inactive. Its original track and
        // MotionDefinePlayer are still in the scene. Keep slot indices intact.
        if (activate && transforms && engineLayoutSetter) {
            Visit(il, layoutClass, scene, [&](void* item, void* go) {
                if (engineLayout) return;
                bool on = true;
                void* args[]{&on};
                if (!il.InvokeSetter(activate, go, args)) return;
                auto* slots = il.Invoke(transforms, item);
                if (!slots || !il.arrayLength(slots)) return;
                engineLayout = il.gcNew(slots,true);
                if (!engineLayout) return;
                auto** data = reinterpret_cast<void**>(static_cast<char*>(slots)+32);
                for (size_t i=0;i<engineLayoutSlots.size() && i<il.arrayLength(slots);++i)
                    engineLayoutSlots[i] = ActorObjectAlive(il,data[i]);
            }, true);
        }
        liveWind.Bind(il,[&](void* cls,auto visit){Visit(il,cls,scene,visit,true);});
        liveWind.BindNativeSetter(il);
        liveWind.BindClock(il);
        engineWindSources=static_cast<unsigned>(liveWind.sources.size());
    }

    struct HeldTranslation {
        int id{};
        std::array<Vec,3> local{};
        std::array<bool,3> valid{};
        bool holdPivot{};
    };
    std::array<HeldTranslation,nativeActorSlots> heldTranslations{}, renderedTranslations{};
    bool suitcaseStage{};
    double renderedAt{-100.};
    // RefreshActors is the only caller. The service is Unity-thread only;
    // web requests read the cached value paired with this controller ID.
    float ScanExternalBaseScale(int controller) const {
        if (!engineLive || !controller || !externalScaleReader) return 0.f;
        const float base = externalScaleReader(externalScaleContext, controller);
        return base >= .25f && base <= 4.f ? base : 0.f;
    }
    std::optional<ModelScale> BoundModelScale(size_t slot) const {
        if (!engineLive || !bindingValid || slot >= bound.size() || !bound[slot]) return {};
        for (const auto& actor : actors) {
            if (actor.id != bound[slot] || !actor.root || !actor.controller || !actor.seatPelvis ||
                !(actor.humanScale > 0.f)) continue;
            if (actor.controllerId && actor.modelScaleBase > 0.f)
                return ModelScale{actor.id, actor.controllerId, actor.modelScaleBase};
        }
        return {};
    }
    void InvalidateScale(size_t slot) {
        // Recompute just the display pivot at a paused playhead. Keep the
        // native translations, director time and physics history intact.
        heldTranslations[slot].holdPivot = renderedTranslations[slot].holdPivot = false;
        lastActorSample.reset();
        nextPlacementLog = -1;
        lateSamples = 0;
    }
    bool ScaleEnabled(size_t slot) const {
        return actorProportionEnabled[slot] || manualScale[slot].percent > 0.f;
    }
    float ManualBodyFactor(size_t slot) {
        auto& request = manualScale[slot];
        if (!request.percent) return 0.f;
        const auto model = BoundModelScale(slot);
        if (!model || !request.Matches(*model) || request.percent < model->Minimum() ||
            request.percent > model->Maximum()) {
            request = {};
            InvalidateScale(slot);
            return 0.f;
        }
        return std::clamp(request.percent / (100.f * model->base), .25f, 4.f);
    }
    void RecordDisplayedPose(UnityIl2CppBridge& il) {
        if (!engineTransport.running) return;
        bool active=false;
        for (size_t i=0;i<bound.size();++i)
            active|=bound[i] && ScaleEnabled(i) && engineScales[i].proportionBone;
        if (!active) return;
        // Read the committed pose after final corrections, never a partially reset animator.
        const auto previous=heldTranslations;
        PausedTranslations(il,true);
        renderedTranslations=heldTranslations;
        heldTranslations=previous;
        renderedAt=proportionTime;
    }
    void EnterPausedPose(UnityIl2CppBridge& il,double seconds) {
        PausedTranslations(il,true);
        if (std::abs(seconds-renderedAt)>.08) return;
        for (size_t i=0;i<bound.size();++i) {
            const auto& shown=renderedTranslations[i];
            if (!bound[i] || !ScaleEnabled(i) || !shown.holdPivot ||
                shown.id!=bound[i] || !shown.valid[2]) continue;
            heldTranslations[i]=shown;
            // Recompute each display pivot from that slot's own restored pose.
            heldTranslations[i].holdPivot=false;
        }
    }
    void PausedTranslations(UnityIl2CppBridge& il,bool capture,void* controller=nullptr) {
        if (!readScalePivot || !writeScalePivot) return;
        for (size_t i=0;i<bound.size();++i) {
            auto& saved=heldTranslations[i];
            if (!bound[i] || (!capture && saved.id!=bound[i])) continue;
            auto it=std::find_if(actors.begin(),actors.end(),[&](const Actor& a){return a.id==bound[i];});
            if (it==actors.end() || (controller && (!it->controller || il.gcTarget(it->controller)!=controller))) continue;
            if (capture) { saved={}; saved.id=bound[i]; }
            auto& lease=engineScales[i];
            // Use the last committed correction even if the native phase already
            // reset Reference before the pause request arrived.
            if (capture) saved.holdPivot=lease.id==saved.id && lease.proportionBone;
            if (!capture && saved.holdPivot && ScaleEnabled(i) &&
                lease.id==saved.id && lease.proportionBone) {
                auto* bone=il.gcTarget(lease.proportionBone);
                if (ActorObjectAlive(il,bone)) {
                    auto restore=[&](void* get,void* set,Vec& value) {
                        auto now=il.ReadValue<Vec>(get,bone,{NAN,NAN,NAN});
                        if (!FinitePosition(now) || SameScale(now,value)) return;
                        void* args[]{value.data()};
                        il.InvokeSetter(set,bone,args);
                    };
                    restore(getBoneLocalScale,setBoneLocalScale,lease.writtenBoneScale);
                    if (lease.pivotOwned) restore(readScalePivot,writeScalePivot,lease.pivotWritten);
                }
            }
            // Store native translations separately from the display pivot.
            const std::array<void*,3> pins{it->root,it->movementRoot,it->seatPelvis};
            for (size_t j=0;j<pins.size();++j) {
                if (!pins[j] || (!capture && !saved.valid[j])) continue;
                auto* tr=il.gcTarget(pins[j]);
                if (!ActorObjectAlive(il,tr)) continue;
                auto current=il.ReadValue<Vec>(readScalePivot,tr,{NAN,NAN,NAN});
                if (!FinitePosition(current)) continue;
                if (capture) { saved.local[j]=current; saved.valid[j]=true; }
                else if (!SameScale(current,saved.local[j])) {
                    void* args[]{saved.local[j].data()};
                    il.InvokeSetter(writeScalePivot,tr,args);
                }
            }
        }
    }

    // SetActorLayout feeds the native root job independently of the bone poses.
    // Reconnect only departing photographic actors, using the presenter's actual
    // slot -> controller association. Live track order and instance IDs differ.
    void ReturnPhotographyLayout(UnityIl2CppBridge& il, const std::array<int,nativeActorSlots>& next) {
        if (!discoveredScene || !engineLayoutSetter) return;
        std::array<void*,nativeActorSlots> leaving{};
        size_t requested=0;
        for (size_t i=0;i<bound.size();++i) {
            if (!bound[i] || std::find(next.begin(),next.end(),bound[i])!=next.end()) continue;
            const auto a=std::find_if(actors.begin(),actors.end(),[&](const Actor& actor){
                return actor.id==bound[i] && !actor.actorsAdded && actor.controller;
            });
            if (a==actors.end()) continue;
            auto* ctrl=il.gcTarget(a->controller);
            if (!ActorObjectAlive(il,ctrl)) continue;
            auto* go=il.Invoke(il.mComponentGetGo,ctrl);
            if (go && il.ReadSceneHandle(go)==discoveredScene) {
                leaving[i]=ctrl;
                ++requested;
            }
        }
        if (!requested) return;
        auto* presenter=il.FindClass("Campus.Photography","Photography3DPresenter");
        auto* photo=il.FindClass("Campus.Photography","PhotographyActor");
        auto* sceneLayout=il.FindClass("Campus.Common","CampusPhotographySceneLayout");
        auto* layoutClass=il.FindClass("Campus.Common","CampusActorLayout");
        auto* current=presenter?il.classGetMethod(presenter,"get_CurrentSceneLayout",0):nullptr;
        auto* at=presenter?il.classGetMethod(presenter,"GetPhotographyActor",1):nullptr;
        auto* controller=photo?il.classGetMethod(photo,"get_Actor",0):nullptr;
        auto* getLayout=sceneLayout?il.classGetMethod(sceneLayout,"get_ActorLayout",0):nullptr;
        auto* data=layoutClass?il.classGetMethod(layoutClass,"GetDataTransforms",0):nullptr;
        size_t returned=0;
        std::string mapping;
        if (current && at && controller && getLayout && data) {
            Visit(il,presenter,discoveredScene,[&](void* view,void*) {
                auto* scene=il.Invoke(current,view);
                auto* layoutObject=scene?il.Invoke(getLayout,scene):nullptr;
                auto* marks=layoutObject?il.Invoke(data,layoutObject):nullptr;
                auto* pin=marks?il.gcNew(marks,true):nullptr;
                if (!pin) return;
                auto** transforms=reinterpret_cast<void**>(static_cast<char*>(il.gcTarget(pin))+32);
                for (int slot=0;slot<int(nativeActorSlots) && size_t(slot)<il.arrayLength(marks);++slot) {
                    void* args[]{&slot};
                    auto* wrapped=il.Invoke(at,view,args);
                    auto* ctrl=wrapped?il.Invoke(controller,wrapped):nullptr;
                    if (!ctrl) continue;
                    auto match=std::find(leaving.begin(),leaving.end(),ctrl);
                    if (match==leaving.end() || !ActorObjectAlive(il,transforms[slot])) continue;
                    void* target[]{transforms[slot]};
                    if (!il.InvokeSetter(engineLayoutSetter,ctrl,target)) continue;
                    mapping+=" "+std::to_string(bound[match-leaving.begin()])+"->"+std::to_string(slot);
                    *match=nullptr;
                    ++returned;
                }
                il.gcFree(pin);
            });
        }
        if (actorReturnLog.write) {
            auto message="[GakuStage] Photography layout rebind requested="+std::to_string(requested)+
                " restored="+std::to_string(returned)+" actor->photoSlot:"+mapping;
            actorReturnLog.write(actorReturnLog.context,returned==requested?GAKU_LOG_INFO:GAKU_LOG_WARNING,message.c_str());
        }
    }

    void ReleaseEngineCast(UnityIl2CppBridge& il, const std::array<int,nativeActorSlots>& next = {}) {
        heldTranslations={}; renderedTranslations={}; renderedAt=-100.;
        for (size_t i=0; i<next.size(); ++i)
            if (!next[i] || next[i] != manualScale[i].actor) manualScale[i] = {};
        for (auto& lease : engineScales)
            if (lease.proportionBone) RestoreActorProportion(il, lease);
        aoFrame={};
        propClock={};
        engineTransport.RestoreRate(il);
        engineTransport.Stopped();
        for (auto& pin : engineControllers) {
            if (!pin) continue;
            auto* controller = il.gcTarget(pin);
            if (ActorObjectAlive(il, controller)) {
                void* clear[]{nullptr};
                il.InvokeSetter(engineLayoutSetter, controller, clear);
            }
            Release(il, pin);
        }
        ReturnPhotographyLayout(il,next);
        for (auto& mark : engineMarks) mark.Clear(il);
        enginePlacement.reset();
    }

    double proportionTime{};
    std::string placementTag;
    RoarTimeline* cutClock{}; // owned by the same runtime, cleared on release
    struct CutTrace {
        double renderMaster{-1.}, renderActor{-1.}, renderLight{-1.};
        double request{-1.}, master{-1.}, light{-1.}, equipment{-1.};
        bool enabled{};
        int frame{-1}, lastShot{-1}, remaining{}, budget{160}, active{-1};
        double previous{}, previousTime{}, previousGap{};
    } cutTrace;
    void TraceCutFrame(int frame, const Vec& position) {
        auto& c=cutTrace;
        if (!c.enabled || !cameraLog.write || !c.budget || frame<0 || frame==c.frame) return;
        const double now=std::chrono::duration<double,std::milli>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        const double gap=c.previous ? now-c.previous : 0.;
        const bool changed=c.lastShot!=cameraShot || cameraPoseSampleTime<c.previousTime-.05;
        if (changed || (nativeCameraSample!=lastLoggedNativeSample)) c.remaining=3;
        if (cutClock && cameraShot>=0 && cameraShot<3 &&
            shots[cameraShot].end-cameraPoseSampleTime<.04) c.remaining=3;
        if (c.remaining>0 && cameraShot>=0 && cameraShot<=18) {
            --c.remaining;
            --c.budget;
            const auto msg=placementTag+" phase=cut frame="+std::to_string(frame)+
                " t="+std::to_string(cameraPoseSampleTime)+" prevT="+std::to_string(c.previousTime)+
                " director="+std::to_string(engineCamera.observed)+" actor="+std::to_string(engineTransport.observed)+
                " shot="+std::to_string(cameraShot)+" active="+std::to_string(c.active)+
                " native="+std::to_string(nativeCameraSample)+" authored="+std::to_string(authoredCameraSample)+
                " gapMs="+std::to_string(gap)+" prevGapMs="+std::to_string(c.previousGap)+
                " xyz="+std::to_string(position[0])+","+std::to_string(position[1])+","+std::to_string(position[2])+
                " focal="+std::to_string(sampledFocalLength)+" overlays="+std::to_string(overlayLastActive)+
                " request="+std::to_string(c.request)+" master="+std::to_string(c.master)+
                " light="+std::to_string(c.light)+" equipment="+std::to_string(c.equipment)+
                " renderMaster="+std::to_string(c.renderMaster)+" renderActor="+std::to_string(c.renderActor)+
                " renderLight="+std::to_string(c.renderLight)+
                " canvasTime="+std::to_string(backgroundTime)+" canvas="+backgroundCanvas.Status()+
                " materials="+std::to_string(backgroundCanvas.Movies().SubmittedMaterials(*cameraBridge))+
                " movieExpected="+std::to_string(backgroundCanvas.Movies().ExpectedFrame())+
                " movieFrame="+std::to_string(backgroundCanvas.Movies().Selected()<0 ? -1 :
                    backgroundCanvas.Movies().Players()[backgroundCanvas.Movies().Selected()].frame)+
                " actorX="+std::to_string(ReadActorProbePose(*cameraBridge).root[0]);
            cameraLog.write(cameraLog.context,GAKU_LOG_INFO,msg.c_str());
        }
        c.frame=frame; c.lastShot=cameraShot; c.previous=now;
        c.previousTime=cameraPoseSampleTime; c.previousGap=gap;
    }
    double nextPlacementLog=-1;
    bool tracePlacement{}, traceRender{}, previousPaused{};
    unsigned lateSamples{};
    static std::string PlacementXZ(const Vec& v) {
        return std::to_string(v[0])+","+std::to_string(v[2]);
    }
    std::string ShadowReadback(UnityIl2CppBridge& il,const Actor& a) {
        if (!il.ready || !a.controller || !il.cRenderer || !il.mRendererBounds) return {};
        auto* controller=il.gcTarget(a.controller);
        auto* owner=controller?il.Invoke(il.mComponentGetGo,controller):nullptr;
        auto* go=il.FindClass("UnityEngine","GameObject");
        auto* skin=il.FindClass("UnityEngine","SkinnedMeshRenderer");
        auto* many=go?il.FindMethodWithParams(go,"GetComponentsInChildren",2,"System.Type","Boolean"):nullptr;
        if (!owner || !skin || !many) return " skin=unavailable";
        bool inactive=false;
        void* args[]{il.typeGetObject(il.classGetType(skin)),&inactive};
        auto* list=args[0]?il.Invoke(many,owner,args):nullptr;
        auto* pin=list?il.gcNew(list,true):nullptr;
        if (!pin) return " skin=missing";
        auto* mode=il.classGetMethod(il.cRenderer,"get_shadowCastingMode",0);
        auto* mask=il.classGetMethod(il.cRenderer,"get_renderingLayerMask",0);
        auto** items=reinterpret_cast<void**>(static_cast<char*>(list)+32);
        std::string result=" shadowPass="+std::to_string(actorShadowPassSupports)+" map="+
            std::to_string(actorShadowMapAllocated)+" filter="+std::to_string(actorShadowFilterMask)+
            " strength="+std::to_string(actorShadowPassStrength)+" skin(layer,mask,cast,centerXYZ,extentXYZ)=";
        unsigned count=0;
        for(uintptr_t k=0,n=il.arrayLength(list);k<n && count<8;++k) {
            auto* r=items[k];
            if (!r || !il.ReadBool(il.mRendererGetEnabled,r)) continue;
            auto* node=il.Invoke(il.mComponentGetGo,r);
            if (!node) continue;
            const auto b=il.ReadValue<std::array<float,6>>(il.mRendererBounds,r,{NAN,NAN,NAN,NAN,NAN,NAN});
            result+="["+std::to_string(il.ReadValue<int>(il.mGoGetLayer,node,-1))+","+
                std::to_string(il.ReadValue<unsigned>(mask,r,0))+","+std::to_string(il.ReadValue<int>(mode,r,-1));
            for (float value:b) result+=","+std::to_string(value);
            result+="]"; ++count;
        }
        il.gcFree(pin);
        return result+" skinCount="+std::to_string(count);
    }
    void TracePlacement(UnityIl2CppBridge& il,const char* phase,double seconds,size_t i,const char* status) {
        if (!actorReturnLog.write || placementTag.empty() || !bound[i]) return;
        const auto& l=engineScales[i];
        std::string msg=placementTag+" phase="+phase+" t="+std::to_string(seconds)+" slot="+std::to_string(i)+
            " actor="+std::to_string(bound[i])+" status="+status+" enabled="+std::to_string(actorProportionEnabled[i])+
            " factor="+std::to_string(l.proportionFactor)+" active="+std::to_string(!!l.proportionBone)+
            " late="+std::to_string(l.lateOverrides);
        const Vec bad{NAN,NAN,NAN};
        for (const auto& a:actors) if (a.id==bound[i]) {
            auto read=[&](auto handle) {
                auto* obj=handle?il.gcTarget(handle):nullptr;
                return obj && ActorObjectAlive(il,obj)?PlacementXZ(il.ReadValue<Vec>(getPosition,obj,bad)):std::string("missing");
            };
            if (a.movementRoot && a.seatPelvis) {
                auto* m=il.gcTarget(a.movementRoot); auto* h=il.gcTarget(a.seatPelvis);
                if (m && h && ActorObjectAlive(il,m) && ActorObjectAlive(il,h)) {
                    const auto goal=il.ReadValue<Vec>(getPosition,m,bad);
                    const auto actual=il.ReadValue<Vec>(getPosition,h,bad);
                    msg+=" hipsMinusMoveMM="+PlacementXZ({1000*(actual[0]-goal[0]),0,1000*(actual[2]-goal[2])});
                }
            }
            if (std::string_view(status)=="readback") msg+=ShadowReadback(il,a);
            msg+=" char="+a.character+" rootXZ="+read(a.root)+" moveXZ="+read(a.movementRoot)+" hipsXZ="+read(a.seatPelvis);
            break;
        }
        msg+=" baseLocalXZ="+PlacementXZ(l.pivotBase)+" targetLocalXZ="+PlacementXZ(l.pivotWritten)+
            " offsetWorldXZ="+PlacementXZ(l.proportionPlacementOffset);
        if (auto* b=l.proportionBone?il.gcTarget(l.proportionBone):nullptr; b && ActorObjectAlive(il,b))
            msg+=" actualLocalXZ="+PlacementXZ(il.ReadValue<Vec>(readScalePivot,b,bad));
        actorReturnLog.write(actorReturnLog.context,GAKU_LOG_INFO,msg.c_str());
    }
    // The existing output callback runs after native evaluation. If a later
    // native writer was observed, leave the slot alone during normal ticks.
    // Fall back to tick if the camera stops rendering or is handed off.
    void FinishEngineProportions(UnityIl2CppBridge& il) {
        if (!engineLive || !bindingValid) return;
        for (size_t i=0;i<engineScales.size();++i) {
            auto& lease=engineScales[i];
            if (!lease.proportionBone || !bound[i] || lease.id!=bound[i] || !ScaleEnabled(i)) continue;
            auto* bone=il.gcTarget(lease.proportionBone);
            if (!ActorObjectAlive(il,bone)) continue;
            const Vec invalid{NAN,NAN,NAN};
            const bool changed=!SameScale(il.ReadValue<Vec>(getBoneLocalScale,bone,invalid),lease.writtenBoneScale) ||
                (lease.pivotOwned && !SameScale(il.ReadValue<Vec>(readScalePivot,bone,invalid),lease.pivotWritten));
            if (changed) {
                ++lease.lateOverrides;
                if (lease.lateOverrides<=32) {
                    TracePlacement(il,"pre-render",proportionTime,i,"native-override");
                    traceRender=true;
                }
            }
            if (changed) {
                UpdateEngineProportions(il,proportionTime,i);
            }
            else if (engineTransport.running && lease.proportionFactor!=1.f) {
                // Animator can advance Hips without touching the parent scale or pivot.
                const auto old=lease.proportionPlacementOffset;
                const auto a=std::find_if(actors.begin(),actors.end(),[&](const Actor& x){return x.id==bound[i];});
                auto* hips=a!=actors.end() && a->seatPelvis?il.gcTarget(a->seatPelvis):nullptr;
                if (!hips || !ActorObjectAlive(il,hips) || !CorrectEngineXZ(il,lease,bone,hips)) {
                    if (lateSamples<8) { ++lateSamples; TracePlacement(il,"render",proportionTime,i,"xz-failed"); }
                } else if (!SameScale(old,lease.proportionPlacementOffset) && lateSamples<8) {
                    ++lateSamples;
                    TracePlacement(il,"render",proportionTime,i,"relative-motion");
                }
            }
            if (lease.proportionBone && lease.proportionFactor!=1.f && actorProps.SlotReady(i)) {
                auto* pivotBone=il.gcTarget(lease.proportionBone);
                if (!pivotBone) continue;
                auto pivot=il.ReadValue<Vec>(getPosition,pivotBone,invalid);
                if (FinitePosition(pivot))
                    actorProps.FinishSuitcase(il,i,bound[i],{pivot,lease.proportionPlacementOffset,
                        lease.proportionFactor,pivotBone,true});
            }
        }
        if(swingProbe.Active() && engineTransport.running){
            for(const auto& actor:actors){
                if(actor.id!=swingProbe.Actor() || !actor.controller || !actor.root)continue;
                auto* root=il.gcTarget(actor.root);
                swingProbe.BeforeEvaluate(il,il.gcTarget(actor.controller),root,proportionTime,false);
                // Native evaluation has already finished. Only the render pose is observable here.
                swingProbe.AfterEvaluate(il,root);
                break;
            }
        }
        if (traceRender) {
            for (size_t i=0;i<bound.size();++i) TracePlacement(il,"render",proportionTime,i,"readback");
            traceRender=false;
        }
    }

    void UpdateEngineProportions(UnityIl2CppBridge& il, double seconds, size_t renderSlot=nativeActorSlots) {
        if (renderSlot==nativeActorSlots) proportionTime=seconds;
        for (size_t i = 0; i < bound.size(); ++i) {
            if (renderSlot!=nativeActorSlots && renderSlot!=i) continue;
            auto& lease = engineScales[i];
            const float manual = ManualBodyFactor(i);
            const float weight = manual > 0.f ? 1.f :
                bound[i] && actorProportionEnabled[i] && ActorProportionReady(i) ? actorProportion.Weight(seconds) : 0.f;
            if (lease.proportionBone && (lease.id != bound[i] || weight <= 0.f))
                RestoreActorProportion(il, lease);
            if (weight <= 0.f) continue;
            if (heldTranslations[i].id==bound[i] && heldTranslations[i].holdPivot &&
                lease.proportionBone && !engineTransport.running && (!manual || manual == lease.proportionFactor)) continue;
            const auto it = std::find_if(actors.begin(), actors.end(), [&](const Actor& a){ return a.id == bound[i]; });
            if (it == actors.end() || !it->root || !it->seatPelvis ||
                !ActorObjectAlive(il, il.gcTarget(it->seatPelvis)) || !(it->humanScale > 0.f)) {
                RestoreActorProportion(il, lease);
                continue;
            }
            auto target = actorProportion;
            if (i < unitProportionScales.size() && unitProportionScales[i] > 0.f)
                target.referenceScale = unitProportionScales[i];
            lease.id = bound[i];
            ApplyActorProportion(il, *it, target, weight, {}, lease, manual);
        }
    }

    bool ControlEngineCast(UnityIl2CppBridge& il, const PausedActorSample& sample, bool paused, bool seek) {
        if (!ActorsActive()) return true;
        const bool placementChanged=!enginePlacement || enginePlacement->settings != sample.settings ||
            enginePlacement->alignment != sample.alignment;
        if (placementChanged) {
            auto* slots = engineLayout ? il.gcTarget(engineLayout) : nullptr;
            for (size_t i = 0; i < bound.size(); ++i) {
                if (!bound[i]) continue;
                const auto& setting = sample.settings[i];
                const bool custom = setting.offset != Vec{} || setting.yaw != 0;
                // A native-only slot stays under Binder control until manually edited.
                const bool extra = engineLayoutSlots[i] && !layout.Has(i);
                const bool follow = setting.followLayout && (layout.Has(i) ||
                    (extra && (custom || engineControllers[i])));
                if (!follow && !engineControllers[i] && !custom && !(extra && !setting.followLayout)) continue;
                const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& a){return a.id == bound[i];});
                if (actor == actors.end() || !actor->controller || !engineLayoutSetter) return false;
                auto* controller = il.gcTarget(actor->controller);
                if (!ActorObjectAlive(il, controller)) return false;
                void* target = nullptr;
                if (follow) {
                    if (!slots || i >= il.arrayLength(slots)) return false;
                    target = reinterpret_cast<void**>(static_cast<char*>(slots) + 32)[i];
                    if (!ActorObjectAlive(il, target)) return false;
                }
                const bool useMark = custom || (extra && !setting.followLayout);
                if (useMark) {
                    auto offset = setting.offset;
                    if (follow) engineMarks[i].origin.reset();
                    if (!follow) {
                        if (!actor->root || !getPosition) return false;
                        auto* root = il.gcTarget(actor->root);
                        if (!ActorObjectAlive(il, root)) return false;
                        auto& origin = engineMarks[i].origin;
                        if (!origin) origin = il.ReadValue<Vec>(getPosition, root, {NAN,NAN,NAN});
                        for (size_t axis=0;axis<3;++axis) {
                            if (!std::isfinite((*origin)[axis])) return false;
                            offset[axis] += (*origin)[axis];
                        }
                    }
                    target = engineMarks[i].Update(il, target, offset, setting.yaw, eulerMethod);
                    if (!target) return false;
                }
                if (target) {
                    if (!engineControllers[i]) engineControllers[i] = il.gcNew(controller, false);
                    if (!engineControllers[i]) return false;
                }
                void* args[]{target};
                if (!il.InvokeSetter(engineLayoutSetter, controller, args)) return false;
                if (!target) Release(il, engineControllers[i]);
                if (!useMark) engineMarks[i].Clear(il);
            }
            enginePlacement = sample;
        }
        auto* director = actorDirector ? il.gcTarget(actorDirector) : nullptr;
        if (liveWind.enabled) {
            liveWind.ConnectImported(il,actors,bound);
            liveWind.Apply(il,actors,bound,sample.seconds);
            liveWind.SubmitNative(il);
        } else if (liveWind.linked || liveWind.borrowedMask) liveWind.Clear(il);
        liveWind.BindShotActors(il,actors,bound,seek && sample.seconds!=engineTransport.lastRequest);
        liveWind.SyncJobs(il,actors,bound,seek && sample.seconds!=engineTransport.lastRequest);
        const bool entering=paused && engineTransport.started && engineTransport.running && !seek && !placementChanged;
        const bool recapture=paused && !entering && (seek || !engineTransport.started ||
            sample.seconds!=engineTransport.lastRequest || placementChanged);
        if (!paused || recapture) heldTranslations={};
        if (seek || placementChanged || recapture) renderedAt=-100.;
        if (entering) EnterPausedPose(il,sample.seconds);
        tracePlacement=!placementTag.empty() && (placementChanged || paused!=previousPaused ||
            sample.seconds>=nextPlacementLog || sample.seconds<nextPlacementLog-2.001 ||
            (seek && sample.seconds!=engineTransport.lastRequest));
        if (tracePlacement) {
            nextPlacementLog=sample.seconds+2.;
            previousPaused=paused;
            for(size_t i=0;i<bound.size();++i) TracePlacement(il,"input",sample.seconds,i,seek?"seek":paused?"pause":"play");
        }
        if (!engineTransport.Control(il, director, sample.seconds, paused, seek,true)) return false;
        if (actorFaceVariants.Active()) UpdateLiveFaces(il, sample.seconds);
        if (tracePlacement) for(size_t i=0;i<bound.size();++i) TracePlacement(il,"native",sample.seconds,i,"control");
        if (paused) {
            PausedTranslations(il,recapture);
            if (recapture) for (auto& pose:heldTranslations) pose.holdPivot=false;
            // A manually changed mark can be consumed in a later native phase.
            // Do not pin the old scene root while its new placement settles.
            if (placementChanged) for (auto& pose:heldTranslations) pose.valid[0]=false;
        }
        UpdateEngineProportions(il, sample.seconds);
        if (tracePlacement) {
            traceRender=true;
            for(size_t i=0;i<bound.size();++i) TracePlacement(il,"update",sample.seconds,i,
                manualScale[i].percent > 0.f ? (engineScales[i].proportionBone ? "manual" : "inactive") :
                !actorProportionEnabled[i]?"disabled":!ActorProportionReady(i)?"no-reference":!engineScales[i].proportionBone?"inactive":"applied");
        }
        for (const auto& actor:actors)
            if (actor.controller) stageFace.HoldNativeScene(il,actor.id,il.gcTarget(actor.controller));
        if (paused) for (size_t i=0;i<bound.size();++i)
            heldTranslations[i].holdPivot=engineScales[i].proportionBone!=nullptr;
        return true;
    }

    StageVirtualCast::Cast VirtualActorFor(UnityIl2CppBridge& il,int id) const {
        if (id) for (const auto& a:actors) if (a.id==id && a.controller && a.player)
            return {il.gcTarget(a.controller),il.gcTarget(a.player),a.head?il.gcTarget(a.head):nullptr};
        return {};
    }
    void SyncVirtualActors(UnityIl2CppBridge& il,const std::array<int,nativeActorSlots>& selected) {
        if (!virtualCast.Enabled()) return;
        StageVirtualCast::Roster roster{};
        for (size_t i=0;i<selected.size();++i) {
            roster[i]=VirtualActorFor(il,selected[i]);
            if (selected[i] && selected[i]==bound[i] && virtualCast.Matches(il,i,roster[i])) continue;
            nativeHeadMask&=~(1u<<i);
            alignedHeadMask&=~(1u<<i);
            if (actorSweat[i].target) RestoreSweat(il,actorSweat[i]);
            for (auto& anchor:actorLightAnchors) if (anchor.slot==i && anchor.headConstraint.Bound())
                anchor.headConstraint.Sync(il,nullptr,0.f);
        }
        virtualCast.Sync(il,roster);
        refreshVirtualCast=false;
    }
    bool ConfigureActors(UnityIl2CppBridge& il, const std::array<int, nativeActorSlots>& selected) {
        auto* director = actorDirector ? il.gcTarget(actorDirector) : nullptr;
        if (!director || !ActorReady() || !setBinding || !clearBinding) {
            CastEvent("director_unavailable",0,selected[0]," director=" + std::to_string(director!=nullptr) +
                " ready=" + std::to_string(ActorReady()) + " set=" + std::to_string(setBinding!=nullptr) +
                " clear=" + std::to_string(clearBinding!=nullptr));
            SyncVirtualActors(il,{});
            return false;
        }
        if (virtualCast.Enabled() && bindingValid && selected==bound) {
            for (size_t i=0;i<selected.size();++i) if (selected[i]) {
                const auto actor=VirtualActorFor(il,selected[i]);
                if (!ActorObjectAlive(il,actor.controller) || (refreshVirtualCast && !virtualCast.Matches(il,i,actor))) {
                    bindingValid=false;
                    break;
                }
            }
            if (bindingValid && (refreshVirtualCast || virtualCast.PendingRelease())) SyncVirtualActors(il,selected);
        }
        // A pure vocal weight change does not require stopping the actor director or resetting physics.
        if (engineLive && bindingValid && selected == bound && selected[0] && HasActor(selected[0]) &&
            forceAuthoredMotion == boundAuthoredMotion && selectedFaces == boundFaces && boundFaces[0] == L"auto" &&
            nativeVocalFaces[0] != boundVocalFaces[0] &&
            std::equal(nativeVocalFaces.begin()+1,nativeVocalFaces.end(),boundVocalFaces.begin()+1) &&
            actorFaceVariants.ActiveFace(0) && actorFaceVariants.WeightsOnly(0,boundVocalFaces[0]) &&
            actorFaceVariants.WeightsOnly(0,nativeVocalFaces[0]) &&
            std::none_of(bound.begin()+1,bound.end(),[](int id){return id!=0;})) {
            if (!actorFaceVariants.Select(il,0,nativeVocalFaces[0])) return false;
            boundVocalFaces = nativeVocalFaces;
            return true;
        }
        if (selected == bound && forceAuthoredMotion == boundAuthoredMotion && selectedFaces == boundFaces && nativeVocalFaces == boundVocalFaces && bindingValid &&
            std::all_of(selected.begin(), selected.end(), [&](int id) { return !id || HasActor(id); })) return true;
        lastActorSample.reset();
        liveWind.Clear(il);
        swingTime.CastChanged();
        for (const auto& actor : actors) {
            if (std::find(selected.begin(), selected.end(), actor.id) != selected.end())
                photographyPlayback.Remember(il, actor.id, il.gcTarget(actor.player),
                    actor.root ? il.gcTarget(actor.root) : nullptr);
        }
        // Snapshot the last native pose before Stop. Leave any subsequent writes by the game intact.
        if (engineLive) stageFace.Capture(il, headHold, 0.);
        il.Invoke(stop, director);
        if (engineLive) ReleaseEngineCast(il,selected);
        RestoreStageActorIk(il);
        headHold.Clear(il);
        for (auto& face : liveFaces) ClearLiveFace(il, face);
        stageFace.Clear(il, headHold);
        pupilControl.Clear(il);
        ReleaseSceneDrivers(il);
        bool ok = true;
        if (engineLive) {
            std::array<void*,nativeActorSlots> cast{};
            for (size_t i=0;i<selected.size();++i) {
                if (!selected[i]) continue;
                const auto it=std::find_if(actors.begin(),actors.end(),[&](const Actor& a){return a.id==selected[i];});
                if (it==actors.end() || !it->controller || !ActorSlotReady(i)) {ok=false;break;}
                cast[i]=il.gcTarget(it->controller);
                if (!ActorObjectAlive(il,cast[i])) {ok=false;break;}
                // Binder owns authored facial curves. Suspend competing photography drivers.
                stageFace.Prepare(il, headHold, i, it->id, it->root ? il.gcTarget(it->root) : nullptr,
                                  cast[i], [](int){return false;}, true);
            }
            ok=ok && liveBinder && liveBinder->SetCast(il,cast);
        }
        for (size_t i = 0; i < tracks.size(); ++i) {
            if (!ActorSlotReady(i)) {
                if (selected[i]) CastEvent("slot_unavailable",i,selected[i]);
                ok &= selected[i] == 0;
                continue;
            }
            auto* track = il.gcTarget(tracks[i]);
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& a) { return a.id == selected[i]; });
            const bool useModelRig = actor != actors.end() && actor->actorsAdded && !forceAuthoredMotion[i];
            const auto check = [&](const char* operation, bool success) {
                if (!success && !engineLive)
                    CastEvent("binding_failed",i,selected[i],std::string(" operation=") + operation +
                        " found=" + std::to_string(actor!=actors.end()) + " track=" + std::to_string(track!=nullptr) +
                        " modelRig=" + std::to_string(useModelRig));
                ok &= success;
            };
            check("face_reset", actorFaceVariants.Select(il, i, {}));
            check("motion_reset", actorMotionVariants.Select(il, i, {}));
            if (actor == actors.end()) check("rig_reset", actorRigMotions.Select(il, i, false));
            if (actor != actors.end()) {
                const auto delimiter = actor->label.find(L" | ");
                auto character = actor->label.substr(0, delimiter);
                const auto modelPrefix = character.find(L"chr_");
                if (modelPrefix != std::wstring::npos && character.size() >= modelPrefix + 8)
                    character = character.substr(modelPrefix + 4, 4);
                check("rig_select", actorRigMotions.Select(il, i, useModelRig, character));
                check("motion_select", actorMotionVariants.Select(il, i, character,
                    !useModelRig && (selectedFaces[i] != L"auto" || nativeVocalFaces[i].empty())));
                // A face variant is composed over the common motion and is only
                // used where no slot-specific secondary-bone adaptation owns it.
                if (actorRigMotions.Status(i) != std::string_view("model_rig")) {
                    const auto& choice = selectedFaces[i];
                    const bool multiSlotStage = std::count_if(tracks.begin(), tracks.end(), [](void* t) { return t != nullptr; }) > 1;
                    const std::wstring automatic = !nativeVocalFaces[i].empty()
                        ? nativeVocalFaces[i]
                        : (multiSlotStage ? std::wstring{} : character);
                    check("face_select", actorFaceVariants.Select(il, i, choice == L"auto" ? automatic : choice));
                }
            }
            if (actor == actors.end()) {
                void* args[]{track};
                check("clear_binding", il.InvokeSetter(clearBinding, director, args) && selected[i] == 0);
            } else {
                auto* target = engineLive ? (ok ? liveBinder->ActorTarget(il,track) : nullptr) : il.gcTarget(actor->player);
                void* args[]{track,target};
                check("set_binding", target && il.InvokeSetter(setBinding, director, args));
            }
        }
        bindingValid = ok && (engineLive || std::all_of(selected.begin(), selected.end(), [](int id) { return id == 0; }) || il.InvokeSetter(rebuild, director, nullptr));
        if (ok && !bindingValid) CastEvent("rebuild_failed",0,selected[0]);
        directorTracks={};
        if(bindingValid){
            BindStageActorIk(il, selected);
            for(size_t i=0;i<tracks.size();++i)
                if(selected[i] && tracks[i]) directorTracks[i].Inspect(il,il.gcTarget(tracks[i]));
        }
        for (size_t slot = 0; slot < selected.size(); ++slot) {
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                return value.id == selected[slot] && value.animation && value.root;
            });
            if (!bindingValid || actor == actors.end()) actorPhysicsHandoffs[slot] = PhysicsHandoff::Idle;
            else if (bound[slot] != selected[slot] || boundAuthoredMotion[slot] != forceAuthoredMotion[slot] ||
                     actorPhysicsHandoffs[slot] == PhysicsHandoff::Idle)
                actorPhysicsHandoffs[slot] = PhysicsHandoff::Pending;
        }
        SyncVirtualActors(il,bindingValid ? selected : std::array<int,nativeActorSlots>{});
        bound = selected;
        if (!monitorLinks.Empty() || !monitorSources.empty()) {
            monitorLinks.Bind(il,[&](size_t slot)->void* {
                if (!bindingValid || !bound[slot]) return nullptr;
                for (const auto& a:actors)
                    if (a.id==bound[slot] && a.controller) return il.gcTarget(a.controller);
                return nullptr;
            });
            const auto actor = std::find_if(actors.begin(), actors.end(),
                [&](const Actor& value) { return bindingValid && bound[0] && value.id == bound[0]; });
            SetMonitorActor(il, actor != actors.end() && actor->controller ? il.gcTarget(actor->controller) : nullptr);
        }
        UpdateVirtualActorEffect(il);
        boundAuthoredMotion = forceAuthoredMotion;
        boundFaces = selectedFaces;
        boundVocalFaces = nativeVocalFaces;
        if (bindingValid) {
            for (auto& lease : placementLeases) {
                if (lease.id && std::find(selected.begin(), selected.end(), lease.id) == selected.end())
                    ReleasePlacement(il, lease, false);
            }
            photographyPlayback.ReleaseUnselected(il, selected, [&](int id) {
                const auto actor = std::find_if(actors.begin(), actors.end(),
                    [&](const Actor& value) { return value.id == id; });
                return !engineLive && actor != actors.end() && ResetActorPhysics(il, *actor) == PhysicsHandoff::Initialized;
            });
        }
        return bindingValid;
    }

    PhysicsHandoff ResetActorPhysics(UnityIl2CppBridge& il, const Actor& actor) {
        if (!actor.animation || !actor.root) return PhysicsHandoff::Unavailable;
        auto* animation = il.gcTarget(actor.animation);
        auto* root = il.gcTarget(actor.root);
        if (!ActorObjectAlive(il, animation) || !ActorObjectAlive(il, root)) return PhysicsHandoff::Unavailable;
        const actor_parameter_probe::Reflection reflect;
        auto* rig = reflect.Object(animation, "_actorAnimationRig");
        auto* rigAnimator = reflect.Object(rig, "_animator");
        auto* animationClass = reflect.objectClass ? reflect.objectClass(animation) : nullptr;
        auto* gameObject = il.FindClass("UnityEngine", "GameObject");
        auto* animatorClass = il.FindClass("UnityEngine", "Animator");
        auto* animatorType = animatorClass ? il.typeGetObject(il.classGetType(animatorClass)) : nullptr;
        auto* getAnimator = il.FindMethodWithParams(gameObject, "GetComponentInChildren", 1, "System.Type");
        auto* owner = il.Invoke(il.mComponentGetGo, root);
        void* args[]{animatorType};
        if (!rigAnimator || !owner || !getAnimator || !animatorType ||
            il.Invoke(getAnimator, owner, args) != rigAnimator || !animationClass) return PhysicsHandoff::Unavailable;
        auto* reset = il.classGetMethod(animationClass, "ResetDynamicSkin", 0);
        auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
        auto returnType = assembly ? reinterpret_cast<void*(*)(void*)>(
            GetProcAddress(assembly, "il2cpp_method_get_return_type")) : nullptr;
        auto* type = reset && returnType ? returnType(reset) : nullptr;
        if (!type || !reflect.typeCode || reflect.typeCode(type) != 0x01) return PhysicsHandoff::Unavailable;
        return actorRuntime.Reset(il, animation, reset) ? PhysicsHandoff::Initialized : PhysicsHandoff::Failed;
    }

    void InitializeBoundActorPhysics(UnityIl2CppBridge& il, bool comparisonFrame) {
        for (size_t slot = 0; slot < bound.size(); ++slot) {
            auto& handoff = actorPhysicsHandoffs[slot];
            if (handoff != PhysicsHandoff::Pending) continue;
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                return value.id == bound[slot] && value.animation && value.root;
            });
            if (comparisonFrame && actor != actors.end() && actor->id == initialResetComparison.actor && initialResetComparison.skip)
                handoff = PhysicsHandoff::SkippedForComparison;
            else
                handoff = actor == actors.end() ? PhysicsHandoff::Unavailable : ResetActorPhysics(il, *actor);
        }
    }

    static FocusAnchor ParseFocusAnchor(std::wstring_view name) {
        if (name == L"Head") return FocusAnchor::Head;
        if (name == L"FocusedEye") return FocusAnchor::FocusedEye;
        if (name == L"HeadFace") return FocusAnchor::Eyes;
        if (name == L"RightHand") return FocusAnchor::RightHand;
        if (name == L"LeftHand") return FocusAnchor::LeftHand;
        return FocusAnchor::Stage;
    }

    Vec FocusPosition(UnityIl2CppBridge& il, void* handle) const {
        auto* transform = handle ? il.gcTarget(handle) : nullptr;
        return transform ? il.ReadValue<Vec>(getPosition, transform, {NAN,NAN,NAN}) : Vec{NAN,NAN,NAN};
    }

    // CampusVirtualActorController.OnBind("FocusedEye") selects Head (10), weight 1.
    // Reproduce FocusedEyeBoneResult.LateUpdate only for an unavailable virtual
    // binding. The authored eye point lives in head space, before constraint and lens offsets.
    static Vec NativeFocusedEye(const Vec& head, const Quat& rotation, const Vec& camera) {
        const auto [x,y,z,w] = rotation;
        const float norm = x*x+y*y+z*z+w*w;
        if (!FiniteFocusPoint(head) || !FiniteFocusPoint(camera) || !(norm>.99f && norm<1.01f))
            return {NAN,NAN,NAN};
        const Vec right{1.f-2.f*(y*y+z*z), 2.f*(x*y+z*w), 2.f*(x*z-y*w)};
        const Vec view = FocusDelta(camera,head);
        const float length = std::sqrt(FocusDot(view,view));
        const float side = length > 1.e-5f ? std::clamp(FocusDot(right,view)/length,0.f,1.f) : 0.f;
        const Quat local{.1f*side-.05f,.05f,.09f,0.f};
        const auto offset = ComposeRotation(ComposeRotation(rotation,local), Quat{-x,-y,-z,w});
        return {head[0]+offset[0],head[1]+offset[1],head[2]+offset[2]};
    }

    Vec ActorFocusPosition(UnityIl2CppBridge& il, const Actor& actor, FocusAnchor anchor) const {
        if (anchor == FocusAnchor::FocusedEye && actor.head && getRotation) {
            auto* bone = il.gcTarget(actor.head);
            if (bone) {
                const auto point = NativeFocusedEye(FocusPosition(il,actor.head),
                    il.ReadValue<Quat>(getRotation,bone),currentCamera.position);
                if (FiniteFocusPoint(point)) return point;
            }
        }
        if (anchor == FocusAnchor::FocusedEye) anchor = FocusAnchor::Eyes;
        if (anchor == FocusAnchor::LeftHand) return FocusPosition(il, actor.leftHand);
        if (anchor == FocusAnchor::RightHand) return FocusPosition(il, actor.rightHand);
        if (anchor == FocusAnchor::Eyes) {
            const auto left = FocusPosition(il, actor.eyes[0]), right = FocusPosition(il, actor.eyes[1]);
            const bool hasLeft = FiniteFocusPoint(left), hasRight = FiniteFocusPoint(right);
            if (hasLeft && hasRight)
                return {(left[0]+right[0]) * .5f, (left[1]+right[1]) * .5f, (left[2]+right[2]) * .5f};
            if (hasLeft) return left;
            if (hasRight) return right;
        }
        return FocusPosition(il, actor.head);
    }

    Vec ResolveActorFocus(UnityIl2CppBridge& il, const Shot& shot,
                          const PortraitFocusCamera& camera, const Vec& authored, const Vec& constraintOffset) {
        if (!bindingValid) return authored;
        if (shot.focusSlot >= 0 && bound[shot.focusSlot]) {
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                return value.id == bound[shot.focusSlot];
            });
            if (actor != actors.end()) {
                auto point = ActorFocusPosition(il, *actor, shot.focusAnchor);
                for (size_t axis = 0; axis < point.size(); ++axis)
                    point[axis] += shot.actorFocusWorldOffset[axis] + constraintOffset[axis];
                if (shot.relativeFocus) {
                    const auto reference = FocusPosition(il, shot.focusReference);
                    if (!FiniteFocusPoint(reference) || !FiniteFocusPoint(authored)) return authored;
                    for (size_t i = 0; i < point.size(); ++i) point[i] += authored[i] - reference[i];
                }
                if (FiniteFocusPoint(point) &&
                    FocusDot(FocusDelta(point, camera.position), camera.forward) > .05f) {
                    focusBinding = shot.focusConstraint ? "actor_constraint" : (shot.relativeFocus ? "actor_offset" : "actor_anchor");
                    focusActorSlot = shot.focusSlot;
                    return point;
                }
            }
        }
        if (shot.focusSlot >= 0 || !shot.portraitMarker || std::abs(shot.focusOffset) > .001f)
            return authored;
        float best = 0.f, second = 0.f;
        Vec face{};
        int subject = -1;
        for (size_t slot = 0; slot < bound.size(); ++slot) {
            if (!bound[slot]) continue;
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                return value.id == bound[slot];
            });
            if (actor == actors.end()) continue;
            const auto point = ActorFocusPosition(il, *actor, FocusAnchor::Eyes);
            const float weight = StagePortraitFocusWeight(camera, authored, point,
                FocusPosition(il, actor->leftHand), FocusPosition(il, actor->rightHand));
            if (weight > best) {
                second = best;
                best = weight;
                face = point;
                subject = static_cast<int>(slot);
            } else second = std::max(second, weight);
        }
        // Leave a group focus or deliberate rack untouched if the subjects are ambiguous.
        const float weight = best * std::clamp((best - second) * 4.f, 0.f, 1.f);
        if (weight < .08f) return authored;
        Vec point{};
        for (size_t i = 0; i < point.size(); ++i) point[i] = std::lerp(authored[i], face[i], weight);
        focusBinding = "portrait_marker";
        focusActorSlot = subject;
        return point;
    }

    bool deduplicateDepth{true}, budgetBokeh{true}, firstSongBokeh{};
    int lastDepthFrame{-1};
    uint64_t depthUpdates{}, depthUpdateNs{};

    void UpdateDepth(UnityIl2CppBridge& il, int frame, bool renderCallback) {
        if (renderCallback && deduplicateDepth && frame >= 0 && frame == lastDepthFrame) return;
        const auto start = std::chrono::steady_clock::now();
        WritePresentation(il);
        lastDepthFrame = frame;
        ++depthUpdates;
        depthUpdateNs += std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - start).count();
    }

    void WritePresentation(UnityIl2CppBridge& il) {
        focusConfirmed = false;
        volumeFocusConfirmed = false;
        sampledFocusDistance = 0.f;
        signedFocusDepth = NAN;
        sampledDepthVolumeMask = 0;
        focusStatus = "no_shot";
        focusBinding = "native";
        focusActorSlot = -1;
        if (cameraShot < 0 || !usePresetDepth) {
            lightingProbe.SetStageDepth(false);
            stageOutput.IncludeVolumeLayers(il, liveWind.enabled ? liveWind.layers : 0);
            focusVolume.Restore(il);
            focusStatus = focusVolume.SuppressStageDepth(il) ? "stage_dof_disabled" : "stage_dof_not_found";
            return;
        }
        focusVolume.RestoreStageDepth(il);
        const auto nativeLayers = focusVolume.DepthLayers(il);
        const auto mask = stageOutput.IncludeVolumeLayers(il, nativeLayers | (liveWind.enabled ? liveWind.layers : 0));
        sampledDepthVolumeMask = nativeLayers & mask;
        const auto& shot = shots[cameraShot];
        float distance = NAN;
        auto* target = shot.focusTarget ? il.gcTarget(shot.focusTarget) : nullptr;
        const auto authoredPoint = FocusPosition(il, shot.focusTarget);
        const auto nativeDistance = [&](const Vec& point) {
            if (!FiniteFocusPoint(point) || !std::isfinite(shot.focusOffset)) return NAN;
            const auto delta = FocusDelta(point, currentCamera.position);
            return std::sqrt(FocusDot(delta, delta)) + shot.focusOffset;
        };
        // The shipped VLCinemachineFocusPoint uses the length of the world-space delta.
        // Prepared scenes can disable a virtual actor whose motion is owned by the real cast.
        auto* owner = target ? il.Invoke(il.mComponentGetGo, target) : nullptr;
        const bool virtualBindingInactive = shot.virtualActorFocus && owner && focusObjectActive &&
            !il.ReadBool(focusObjectActive, owner);
        Vec constraintOffset{};
        bool useActorConstraint = false;
        if (shot.focusConstraint) {
            auto* c = il.gcTarget(shot.focusConstraint);
            const auto source = SingleFocusSource(il, c);
            auto* go = source.transform ? il.Invoke(il.mComponentGetGo, source.transform) : nullptr;
            if (go && source.transform == il.gcTarget(shot.focusConstraintSource) &&
                source.weight == 1.f && !il.ReadValue<bool>(focusObjectActive, go, true) &&
                il.ReadBool(focusApi.enabled, c) && il.ReadBool(focusApi.active, c) &&
                il.ReadValue<int>(focusApi.axes, c, 0) == 7 && il.ReadValue<float>(focusApi.weight, c, 0.f) == 1.f) {
                constraintOffset = il.ReadValue<Vec>(focusApi.offset, c, {NAN,NAN,NAN});
                useActorConstraint = FiniteFocusPoint(constraintOffset);
            }
        }
        if (exclusiveUnit && panoramaActive) {
            const auto slot=panoramaActive-1;
            for(const auto& actor:actors) if(actor.id==bound[slot] && actor.head) {
                const auto delta=FocusDelta(FocusPosition(il,actor.head),currentCamera.position);
                distance=std::sqrt(FocusDot(delta,delta));
                focusActorSlot=int(slot);
                focusBinding="exclusive_head";
                break;
            }
        } else if (!virtualBindingInactive && !useActorConstraint) {
            distance = nativeDistance(authoredPoint);
            if (distance > .05f) focusBinding = "native_marker_distance";
        }
        const auto& [x, y, z, w] = currentCamera.rotation;
        const float norm = x*x + y*y + z*z + w*w;
        if (std::isfinite(norm) && norm > 0.5f) {
            const Vec right{1.f - 2.f*(y*y + z*z)/norm, 2.f*(x*y + z*w)/norm, 2.f*(x*z - y*w)/norm};
            const Vec up{2.f*(x*y - z*w)/norm, 1.f - 2.f*(x*x + z*z)/norm, 2.f*(y*z + x*w)/norm};
            const Vec forward{2.f*(x*z + y*w)/norm, 2.f*(y*z - x*w)/norm, 1.f - 2.f*(x*x + y*y)/norm};
            auto point = authoredPoint;
            if(exclusiveUnit && panoramaActive && focusActorSlot>=0)
                for(const auto& actor:actors) if(actor.id==bound[focusActorSlot] && actor.head)
                    point=FocusPosition(il,actor.head);
            if (!(distance > .05f)) {
                const PortraitFocusCamera camera{currentCamera.position, right, up, forward,
                    sampledFocalLength, liveLensSensorHeight, liveLensAspect};
                if (!shot.focusConstraint || useActorConstraint)
                    point = ResolveActorFocus(il, shot, camera, authoredPoint, constraintOffset);
                if (focusActorSlot >= 0) distance = nativeDistance(point);
                else if (useActorConstraint) distance = nativeDistance(authoredPoint);
            }
            if (FiniteFocusPoint(point) && distance > .05f)
                signedFocusDepth = FocusDot(FocusDelta(point, currentCamera.position), forward);
        }
        const bool validDistance = std::isfinite(distance) && distance > 0.05f;
        if (validDistance) distance=fine.Focus(distance);
        lightingProbe.SetStageDepth(true, validDistance ? distance : NAN,fine.focusM,fine.spread);
        if (validDistance) {
            sampledFocusDistance = distance;
            if (lightingProbe.HasStageDepth()) {
                focusStatus = "target_sampled_for_render";
                return;
            }
            focusConfirmed = volumeFocusConfirmed = focusVolume.Apply(il, distance, mask);
            focusStatus = focusVolume.Status();
            if (focusConfirmed) return;
        }
        focusVolume.Restore(il);
        const float authored = focusVolume.AuthoredFocus(il, mask);
        if (std::isfinite(authored)) {
            sampledFocusDistance = authored;
            if (fine.focusM!=0.f && !lightingProbe.HasStageDepth() && authored>.05f &&
                focusVolume.Apply(il,fine.Focus(authored),mask)) {
                sampledFocusDistance=fine.Focus(authored);
                focusConfirmed=volumeFocusConfirmed=true;
                focusStatus=focusVolume.Status();
                return;
            }
            focusStatus = "native_authored_focus";
        } else if (!std::isfinite(distance) || distance <= 0.05f) {
            focusStatus = target ? "invalid_depth" : "missing_target";
        }
    }

    bool SampleAuthoredCamera(UnityIl2CppBridge& il, const Shot& shot, void* transform,
                              double localTime, float fov, CameraPose& result) {
        if (!std::all_of(shot.poseCurves.begin(), shot.poseCurves.end(),
                         [](const auto& curve) { return curve.HasKeys(); })) return false;
        CameraPose sample{{}, {}, fov};
        for (size_t i = 0; i < sample.position.size(); ++i) sample.position[i] = shot.poseCurves[i].Sample(localTime);
        for (size_t i = 0; i < sample.rotation.size(); ++i) sample.rotation[i] = shot.poseCurves[3 + i].Sample(localTime);
        if (auto* parent = transform ? il.Invoke(cameraGetParent, transform) : nullptr) {
            if (!cameraTransformPoint) return false;
            void* args[]{sample.position.data()};
            sample.position = il.ReadValue<Vec>(cameraTransformPoint, parent, {NAN,NAN,NAN}, args);
            const auto [x,y,z,w] = il.ReadValue<Quat>(getRotation, parent, {NAN,NAN,NAN,NAN});
            const auto [a,b,c,d] = sample.rotation;
            sample.rotation = {w*a+x*d+y*c-z*b, w*b-x*c+y*d+z*a,
                               w*c+x*b-y*a+z*d, w*d-x*a-y*b-z*c};
        }
        float norm = 0.f;
        for (float component : sample.rotation) norm += component * component;
        if (!std::isfinite(norm) || norm < .5f ||
            !std::all_of(sample.position.begin(), sample.position.end(), [](float v) { return std::isfinite(v); }))
            return false;
        const float length = std::sqrt(norm);
        for (float& component : sample.rotation) component /= length;
        result = sample;
        return true;
    }

    bool WriteCamera(UnityIl2CppBridge& il, void* camera, void* transform, CameraPose pose) {
        if (!camera || !transform || !cameraSetLocalPose) return false;
        if (auto* parent = il.Invoke(cameraGetParent, transform)) {
            void* points[]{pose.position.data()};
            pose.position = il.ReadValue<Vec>(cameraInversePoint, parent, {NAN,NAN,NAN}, points);
            if (!std::all_of(pose.position.begin(), pose.position.end(), [](float v) { return std::isfinite(v); })) return false;
            const auto [x,y,z,w] = il.ReadValue<Quat>(getRotation, parent);
            const auto norm = x*x + y*y + z*z + w*w;
            if (!std::isfinite(norm) || norm < 0.5f) return false;
            const auto [a,b,c,d] = pose.rotation;
            pose.rotation = {(w*a-x*d-y*c+z*b)/norm, (w*b+x*c-y*d-z*a)/norm,
                             (w*c-x*b+y*a-z*d)/norm, (w*d+x*a+y*b+z*c)/norm};
        }
        writingCamera = true;
        void* args[]{pose.position.data(), pose.rotation.data()};
        void* lens[]{&pose.fov};
        const bool written = il.InvokeSetter(cameraSetLocalPose, transform, args) && il.InvokeSetter(setFov, camera, lens);
        writingCamera = false;
        return written;
    }

    void ApplyFilmGate(UnityIl2CppBridge& il, void* camera, float barHeight) {
        if (!getCameraRect || !setCameraRect || !setCameraAspect || !resetCameraAspect) return;
        if (barHeight <= 0.f || !stageOutput.RendersDirectly(il)) {
            if (nativeFilmGate) {
                void* args[]{originalCameraRect.data()};
                il.InvokeSetter(setCameraRect, camera, args);
                il.InvokeSetter(resetCameraAspect, camera, nullptr);
                nativeFilmGate = false;
            }
            return;
        }
        const auto current = il.ReadValue<std::array<float, 4>>(getCameraRect, camera);
        if (!nativeFilmGate) originalCameraRect = current;
        auto gate = originalCameraRect;
        if (gate[2] <= 0.f || gate[3] <= 0.f) return;
        gate[1] += gate[3] * barHeight;
        gate[3] *= 1.f - 2.f * barHeight;
        void* rectArgs[]{gate.data()}, *aspectArgs[]{&liveLensAspect};
        if (gate != current && !il.InvokeSetter(setCameraRect, camera, rectArgs)) return;
        nativeFilmGate = true;
        il.InvokeSetter(setCameraAspect, camera, aspectArgs);
    }

    void* PhotographyControlsGroup(UnityIl2CppBridge& il, int ownerScene) {
        auto* cached = photoOverlayRoot ? il.gcTarget(photoOverlayRoot) : nullptr;
        if (ActorObjectAlive(il, cached)) return cached;
        if (GetTickCount64() < nextPhotoOverlayProbe) return nullptr;
        nextPhotoOverlayProbe = GetTickCount64() + 500;
        Release(il, photoOverlayRoot);
        auto* view = il.FindClass("Campus.Photography", "PhotographyPhotoContentView");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* endButton = view ? il.classGetMethod(view, "get_EndButton", 0) : nullptr;
        auto* parent = transform ? il.classGetMethod(transform, "get_parent", 0) : nullptr;
        if (!endButton || !parent || !getTransform) return nullptr;
        void* group{};
        bool ambiguous{};
        const auto scan = [&](int scene) {
            Visit(il, view, scene, [&](void* component, void*) {
                auto* control = il.Invoke(endButton, component);
                auto* object = control ? il.Invoke(il.mComponentGetGo, control) : nullptr;
                auto* item = object ? il.Invoke(getTransform, object) : nullptr;
                for (int depth = 0; item && depth < 16; ++depth, item = il.Invoke(parent, item)) {
                    if (Name(il, item) != L"UIOverlayContent") continue;
                    auto* controls = il.Invoke(parent, item);
                    if (Name(il, controls) != L"UICanvasGroup") break;
                    ambiguous |= group && group != controls;
                    group = controls;
                    break;
                }
            });
        };
        if (ownerScene) scan(ownerScene);
        if (!group) scan(0);
        if (group && !ambiguous) photoOverlayRoot = il.gcNew(group, false);
        return photoOverlayRoot ? il.gcTarget(photoOverlayRoot) : nullptr;
    }

    // FindObjectsOfType traverses the entire game even when no surface matches.
    // A native Live has a bound graph (including inactive volumes). Keep sampling
    // it every frame, but retry global discovery on pause or a binding change.
    static bool DiscoveryDue(ULONGLONG now, ULONGLONG next, bool continuous) {
        return !next || (!continuous && now >= next);
    }

    void* PhotographyUiRoot(UnityIl2CppBridge& il, int ownerScene, int width, int height, bool continuous) {
        auto* texture = stageOutput.PresentationTexture(il);
        if (photoLetterboxTexture != texture || photoProbeOwner != ownerScene ||
            photoProbeWidth != width || photoProbeHeight != height || photoProbeBars != textureLetterbox) {
            photoProbeOwner = ownerScene;
            photoProbeWidth = width;
            photoProbeHeight = height;
            photoProbeBars = textureLetterbox;
            Release(il, photoUiRoot);
            photoLetterboxTexture = texture;
            nextPhotoUiProbe = 0;
        }
        auto* cached = photoUiRoot ? il.gcTarget(photoUiRoot) : nullptr;
        if (ActorObjectAlive(il, cached)) return cached;
        const auto now = GetTickCount64();
        if (photoUiRoot) nextPhotoUiProbe = 0; // A previously bound Unity object was destroyed.
        if (!DiscoveryDue(now, nextPhotoUiProbe, continuous)) return nullptr;
        nextPhotoUiProbe = now + 500;
        Release(il, photoUiRoot);
        letterboxParent = "unbound";
        auto* view = il.FindClass("Campus.Photography", "PhotographyPhotoContentView");
        auto* canvas = il.FindClass("UnityEngine", "Canvas");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* findCanvas = go ? il.FindMethodWithParams(go, "GetComponentInParent", 1, "System.Type") : nullptr;
        auto* rootCanvas = canvas ? il.classGetMethod(canvas, "get_rootCanvas", 0) : nullptr;
        auto* mode = canvas ? il.classGetMethod(canvas, "get_renderMode", 0) : nullptr;
        auto* type = canvas ? il.typeGetObject(il.classGetType(canvas)) : nullptr;
        if (!view || !type || !findCanvas || !rootCanvas || !mode) return nullptr;
        if (texture) {
            letterboxNativeSurfaces = 0;
            auto* vlTexture = stageOutput.NativePresentationTexture(il);
            auto* targetImage = il.FindClass("VL.Rendering", "VLSRPTargetImage");
            auto* nativeImage = targetImage ? il.classGetMethod(targetImage, "get_image", 0) : nullptr;
            auto* nativeRect = targetImage ? il.classGetMethod(targetImage, "get_rectTransform", 0) : nullptr;
            auto* controllerType = il.FindClass("VL.Rendering", "VLSRPCameraController");
            auto* nativeCamera = controllerType ? il.classGetMethod(controllerType, "get_mainCamera", 0) : nullptr;
            auto* nativeTexture = controllerType ? il.classGetMethod(controllerType, "get_targetTexture", 0) : nullptr;
            void* composed{};
            if (nativeCamera) Visit(il, controllerType, 0, [&](void* controller, void*) {
                auto* controllerCamera = il.Invoke(nativeCamera, controller);
                if (controllerCamera != stageOutput.Source(il) && controllerCamera != stageOutput.Output(il)) return;
                composed = il.Invoke(nativeTexture, controller);
            });
            auto* raw = il.FindClass("UnityEngine.UI", "RawImage");
            auto* getTexture = raw ? il.classGetMethod(raw, "get_texture", 0) : nullptr;
            auto* behaviour = il.FindClass("UnityEngine", "Behaviour");
            auto* isActive = behaviour ? il.classGetMethod(behaviour, "get_isActiveAndEnabled", 0) : nullptr;
            auto* objectClass = il.FindClass("UnityEngine", "Object");
            auto* getInstanceId = objectClass ? il.classGetMethod(objectClass, "GetInstanceID", 0) : nullptr;
            const auto id = [&](void* value) { return value ? il.ReadValue<int>(getInstanceId, value) : 0; };
            const int targetId = id(texture), vlId = id(vlTexture), composedId = id(composed);
            void* surface{};
            int rank{};
            bool ambiguous{};
            const auto consider = [&](void* image, void* transform, void* value) {
                if (!image || !transform || !value || !il.ReadBool(isActive, image)) return;
                const int valueId = id(value);
                const auto matches = [&](void* candidate, int candidateId) {
                    return value == candidate || (valueId && valueId == candidateId);
                };
                const int score = matches(texture, targetId) || matches(vlTexture, vlId) ? 2
                    : matches(composed, composedId) ? 1 : 0;
                if (!score || score < rank) return;
                if (score > rank) {
                    rank = score;
                    surface = transform;
                    ambiguous = false;
                } else if (surface != transform) ambiguous = true;
            };
            auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
            auto getClass = assembly ? reinterpret_cast<void*(*)(void*)>(GetProcAddress(assembly, "il2cpp_object_get_class")) : nullptr;
            auto assignable = assembly ? reinterpret_cast<bool(*)(void*, void*)>(
                GetProcAddress(assembly, "il2cpp_class_is_assignable_from")) : nullptr;
            auto* graphic = il.FindClass("UnityEngine.UI", "Graphic");
            auto* mainTexture = graphic ? il.classGetMethod(graphic, "get_mainTexture", 0) : nullptr;
            auto virtualMethod = assembly ? reinterpret_cast<void*(*)(void*,void*)>(
                GetProcAddress(assembly, "il2cpp_object_get_virtual_method")) : nullptr;
            if (nativeImage && nativeRect && isActive && getClass && assignable) {
                Visit(il, targetImage, 0, [&](void* component, void*) {
                    if (!il.ReadBool(isActive, component)) return;
                    auto* image = il.Invoke(nativeImage, component);
                    if (!image) return;
                    auto* imageClass = getClass(image);
                    auto* accessor = raw && getTexture && assignable(raw, imageClass) ? getTexture
                        : graphic && mainTexture && virtualMethod && assignable(graphic, imageClass)
                            ? virtualMethod(image, mainTexture) : nullptr;
                    if (!accessor) return;
                    ++letterboxNativeSurfaces;
                    consider(image, il.Invoke(nativeRect, component), il.Invoke(accessor, image));
                });
                if (surface && !ambiguous) {
                    photoUiRoot = il.gcNew(surface, false);
                    if (photoUiRoot) letterboxParent = "vl_target_image";
                }
            }
            if (!photoUiRoot) {
                surface = nullptr;
                rank = 0;
                ambiguous = false;
                if (getTexture && isActive) Visit(il, raw, 0, [&](void* image, void* object) {
                    consider(image, il.Invoke(getTransform, object), il.Invoke(getTexture, image));
                });
                if (surface && !ambiguous) {
                    photoUiRoot = il.gcNew(surface, false);
                    if (photoUiRoot) letterboxParent = "target_texture_image";
                }
            }
            return photoUiRoot ? il.gcTarget(photoUiRoot) : nullptr;
        }
        const auto findRoot = [&](int scene) {
            void* found = nullptr;
            bool ambiguous = false;
            Visit(il, view, scene, [&](void*, void* object) {
                void* args[]{type};
                auto* ui = il.Invoke(findCanvas, object, args);
                auto* root = ui ? il.Invoke(rootCanvas, ui) : nullptr;
                const int renderMode = root ? il.ReadValue<int>(mode, root, -1) : -1;
                if (renderMode != 0 && renderMode != 1) return;
                auto* owner = il.Invoke(il.mComponentGetGo, root);
                auto* transform = owner ? il.Invoke(getTransform, owner) : nullptr;
                if (!transform) return;
                if (found && found != transform) ambiguous = true;
                found = transform;
            });
            return ambiguous ? nullptr : found;
        };
        auto* root = ownerScene ? findRoot(ownerScene) : nullptr;
        if (!root) root = findRoot(0);
        if (root) photoUiRoot = il.gcNew(root, false);
        if (photoUiRoot) letterboxParent = "photography_canvas";
        return photoUiRoot ? il.gcTarget(photoUiRoot) : nullptr;
    }

    // Keep FOV consumers (including VLOutline) in sync even if the matrix
    // already matches. The Brain may have restored its default FOV meanwhile.
    void SyncLiveFieldOfView(UnityIl2CppBridge& il, void* camera) {
        if (!presetProjectionActive || !getFov || !setFov || !getPhysicalCamera ||
            il.ReadBool(getPhysicalCamera, camera)) return;
        float expected = ProjectionVerticalDegrees(presetProjection);
        if (!expected || std::abs(il.ReadValue<float>(getFov, camera, NAN) - expected) < .001f) return;
        void* args[]{&expected};
        if (!il.InvokeSetter(setFov, camera, args)) return;
        // Preserve lens shift, clipping and framing if Unity rebuilt the projection.
        if (il.ReadValue<StageProjection>(getProjection, camera) != presetProjection) {
            void* matrix[]{presetProjection.data()};
            il.InvokeSetter(setProjection, camera, matrix);
        }
    }

    bool ApplyPresetProjection(UnityIl2CppBridge& il, void* camera) {
        if (!presetProjectionActive) return false;
        auto current = il.ReadValue<StageProjection>(getProjection, camera);
        if (current == presetProjection) return true;
        // A late camera update can change clip planes or lens shift. Fit the fresh
        // matrix instead of restoring the earlier matrix over those changes.
        if (!SetHorizontalFraming(current, presetProjection[0], presetProjection[5] / presetProjection[0])) return false;
        void* args[]{current.data()};
        if (!il.InvokeSetter(setProjection, camera, args) ||
            il.ReadValue<StageProjection>(getProjection, camera) != current) return false;
        presetProjection = current;
        return true;
    }

    void UpdatePresetProjection(UnityIl2CppBridge& il, void* camera, bool useLiveZoom, float focalLength,
                                bool rendersToTexture, void* presentation, float screenAspect) {
        presetProjectionActive = false;
        presetLensSource = "automatic";
        if (!getProjection || !setProjection || !resetProjection) return;
        const auto width = il.ReadValue<int>(getPixelWidth, camera);
        const auto height = il.ReadValue<int>(getPixelHeight, camera);
        const float pixelAspect = width > 0 && height > 0 ? static_cast<float>(width) / height : 0.f;
        float surfaceAspect = 0.f;
        if (rendersToTexture && presentation && getPresentationRect) {
            const auto rect = il.ReadValue<std::array<float, 4>>(getPresentationRect, presentation);
            if (rect[2] > 0.f && rect[3] > 0.f) surfaceAspect = rect[2] / rect[3];
        }
        // The photo compositor can display a render texture using a different
        // aspect ratio from its allocation. Fit the final image, not the texture.
        const bool wideGate = nativeFilmGate || presentationFit.Active();
        const float outputAspect = CameraPresentationAspect(wideGate, rendersToTexture, surfaceAspect,
                                                             screenAspect, pixelAspect, liveLensAspect);
        presetDisplayAspect = outputAspect;
        float horizontal = 0.f;
        if (useLiveZoom) {
            if (setPhysicalCamera) {
                bool physical = true;
                void* pArgs[]{&physical};
                il.InvokeSetter(setPhysicalCamera, camera, pArgs);
            }
            if (setSensorSize && std::isfinite(liveLensSensorHeight) && liveLensSensorHeight > 0.f &&
                std::isfinite(liveLensAspect) && liveLensAspect > 0.f) {
                std::array<float, 2> sensor{liveLensSensorHeight * liveLensAspect, liveLensSensorHeight};
                void* args[]{sensor.data()};
                il.InvokeSetter(setSensorSize, camera, args);
            }
            if (setCameraFocalLength && std::isfinite(focalLength) && focalLength > 0.f) {
                float fl = focalLength;
                void* fArgs[]{&fl};
                il.InvokeSetter(setCameraFocalLength, camera, fArgs);
            }
            horizontal = LiveHorizontalMagnification(focalLength, liveLensSensorHeight, liveLensAspect);
        } else if (auto* source = stageOutput.Source(il); source && ActorObjectAlive(il, source)) {
            const auto photography = il.ReadValue<StageProjection>(getProjection, source);
            if (IsPerspectiveProjection(photography)) horizontal = photography[0];
            if (getPhysicalCamera && setPhysicalCamera) {
                bool physical = il.ReadBool(getPhysicalCamera, source);
                void* args[]{&physical};
                il.InvokeSetter(setPhysicalCamera, camera, args);
                if (physical && getSensorSize && setSensorSize && getCameraFocalLength && setCameraFocalLength) {
                    auto sensor = il.ReadValue<std::array<float, 2>>(getSensorSize, source, {NAN,NAN});
                    float focal = il.ReadValue<float>(getCameraFocalLength, source, NAN);
                    if (sensor[0] > 0.f && sensor[1] > 0.f && focal > 0.f) {
                        void* sensorArgs[]{sensor.data()}, *focalArgs[]{&focal};
                        il.InvokeSetter(setSensorSize, camera, sensorArgs);
                        il.InvokeSetter(setCameraFocalLength, camera, focalArgs);
                    }
                }
            }
        }
        presetProjection = il.ReadValue<StageProjection>(getProjection, camera);
        // Adjust only the independent projection. Blends read the original lens on the next tick.
        presetProjectionActive = SetHorizontalFraming(presetProjection, horizontal * fine.zoom, outputAspect);
        if (ApplyPresetProjection(il, camera)) {
            presetLensSource = useLiveZoom ? "live" : "photography";
            if (useLiveZoom) SyncLiveFieldOfView(il, camera);
        }
        else {
            presetProjectionActive = false;
            il.InvokeSetter(resetProjection, camera, nullptr);
        }
    }

    // BeginCameraRendering dispatches managed callbacks before culling. Recheck
    // the hkne001 anchor after dispatch without evaluating the director again.
    bool RepairDisplacedAnchor(UnityIl2CppBridge& il, bool beforeSkin=false) {
        auto& l=engineScales[0];
        if (!engineLive || !bindingValid || !suitcaseStage || !ScaleEnabled(0) ||
            !engineTransport.running || !bound[0] || l.id!=bound[0] ||
            !l.proportionBone || l.proportionFactor==1.f) return false;
        for (const auto& a:actors) if (a.id==bound[0] && a.movementRoot && a.seatPelvis) {
            auto* m=il.gcTarget(a.movementRoot);
            auto* h=il.gcTarget(a.seatPelvis);
            auto* b=il.gcTarget(l.proportionBone);
            if (!ActorObjectAlive(il,m) || !ActorObjectAlive(il,h) || !ActorObjectAlive(il,b)) return false;
            const Vec bad{NAN,NAN,NAN};
            const auto goal=il.ReadValue<Vec>(getPosition,m,bad);
            const auto actual=il.ReadValue<Vec>(getPosition,h,bad);
            if (!FinitePosition(goal) || !FinitePosition(actual) ||
                (std::abs(goal[0]-actual[0])<.001f && std::abs(goal[2]-actual[2])<.001f)) return false;
            auto* parent=il.Invoke(proportionGetParent,b);
            if (!parent || il.Invoke(proportionGetParent,m)!=parent) return false;
            if (postAnchorSamples++<24) {
                TracePlacement(il,beforeSkin?"canvas":"post-camera",proportionTime,0,"anchor-displaced");
                traceRender=true;
            }
            // At the canvas boundary only restore the parent transform. Props
            // and the bounds readback must stay in the output camera callback.
            if (beforeSkin) UpdateEngineProportions(il,proportionTime,0);
            else FinishEngineProportions(il);
            const auto corrected=il.ReadValue<Vec>(getPosition,h,bad);
            return FinitePosition(corrected) && std::abs(goal[0]-corrected[0])<.001f &&
                std::abs(goal[2]-corrected[2])<.001f;
        }
        return false;
    }
    unsigned postAnchorSamples{};
    // These boundaries belong to the cast, including free-camera playback.
    // A native AO sample is reusable until the corrected pose changes.
    using ActorAOFn=void(*)(void*,void*);
    inline static ActorAOFn originalActorAO{};
    inline static std::atomic<NativePerformance*> poseOwner{};
    GakuHookService poseHooks{};
    UnityIl2CppBridge* poseBridge{};
    DWORD poseThread{};
    void* aoTarget{};
    bool checkingPose{};
    struct AOSample { int actor{}, frame{-1}; };
    std::array<AOSample,nativeActorSlots> aoFrame{};
    uint64_t nativeAOCalls{}, canvasPoseChecks{}, earlyPoseRepairs{};

    bool PrepareSkinPose(UnityIl2CppBridge& il,size_t i,const char* phase) {
        if (!engineLive || !bindingValid || i>=bound.size() || !bound[i] ||
            !ScaleEnabled(i) || !engineTransport.running) return false;
        auto& l=engineScales[i];
        if (!l.proportionBone || l.id!=bound[i]) return false;
        auto* bone=il.gcTarget(l.proportionBone);
        if (!ActorObjectAlive(il,bone)) return false;
        const Vec bad{NAN,NAN,NAN};
        const auto pos=il.ReadValue<Vec>(readScalePivot,bone,bad);
        const auto scale=il.ReadValue<Vec>(getBoneLocalScale,bone,bad);
        if (!FinitePosition(pos) || !FinitePosition(scale)) return false;
        const bool owned=l.pivotOwned;
        const bool reset=!SameScale(scale,l.writtenBoneScale) ||
            (l.pivotOwned && !SameScale(pos,l.pivotWritten));
        if (reset && earlyPoseRepairs<24) TracePlacement(il,phase,proportionTime,i,"native-override");
        // Also handle motion of the pelvis with an unchanged parent.
        UpdateEngineProportions(il,proportionTime,i);
        if (!l.proportionBone || l.id!=bound[i]) return false;
        const bool changed=!SameScale(scale,l.writtenBoneScale) ||
            ((owned || l.pivotOwned) && !SameScale(pos,l.pivotWritten)) || reset;
        if (reset && ++earlyPoseRepairs<=24) traceRender=true;
        return changed;
    }
    void PoseBoundary(UnityIl2CppBridge& il,void* nativeAO) {
        if (!engineLive || !bindingValid || checkingPose) return;
        checkingPose=true;
        const int frame=faceProbeFrame?il.ReadValue<int>(faceProbeFrame,nullptr,-1):-1;
        if (!nativeAO) ++canvasPoseChecks;
        for (size_t i=0;i<bound.size();++i) {
            if (!bound[i]) continue;
            const auto a=std::find_if(actors.begin(),actors.end(),[&](const Actor& a){return a.id==bound[i];});
            if (a==actors.end() || !a->controller) continue;
            auto* controller=il.gcTarget(a->controller);
            if (!ActorObjectAlive(il,controller)) continue;
            if (nativeAO && actorRuntime.ActorAO(il,controller)!=nativeAO) continue;
            if (!engineTransport.running) PausedTranslations(il,false,controller);
            const bool changed=PrepareSkinPose(il,i,nativeAO?"native-ao":"canvas");
            auto& sample=aoFrame[i];
            if (nativeAO) {
                ++nativeAOCalls;
                sample={bound[i],frame};
                break;
            }
            if (!changed && (frame<0 || (sample.actor==bound[i] && sample.frame==frame))) continue;
            const auto before=actorRuntime.aoRefreshes;
            actorRuntime.RefreshAO(il,controller);
            if (before!=actorRuntime.aoRefreshes) sample={bound[i],frame};
        }
        if (!nativeAO) {
            FlushPoseProp(il,frame);
            if (!currentCameraValid) RecordDisplayedPose(il);
        }
        checkingPose=false;
    }
    static void BeforeActorAO(void* instance,void* method) {
        auto* owner=poseOwner.load(std::memory_order_acquire);
        if (instance && owner && GetCurrentThreadId()==owner->poseThread && owner->poseBridge)
        {
            auto& il=*owner->poseBridge;
            owner->PoseBoundary(il,instance);
            // VirtualActor attachments must move before the constraints consume
            // them. A later canvas update cannot repair the light direction.
            if (owner->outputSample.pending && owner->cutClock && owner->engineTransport.running &&
                owner->cameraShot>=0 && size_t(owner->cameraShot)<owner->shots.size() &&
                !owner->actorLightAnchors.empty() && owner->cutClock->ActorLightsEnabled() &&
                owner->cutClock->MasterTime(il)>=owner->shots[owner->cameraShot].end)
                owner->SyncActorLightAnchors(il,true);
        }
        if (originalActorAO) originalActorAO(instance,method);
    }
    struct OutputSample {
        bool pending{},zoom{},depth{},bars{};
        int scene{};
        double request{};
        bool realtime{};
    } outputSample;
    bool moviePending{};
    void PresentMovie(UnityIl2CppBridge& il) {
        if (!moviePending || !cutClock) return;
        moviePending=false;
        const double t=cutClock->LightingDirectorTime(il,5);
        if (t>=0 && std::abs(t-backgroundTime)<.25) backgroundTime=t;
        backgroundCanvas.AdvanceMovies(il,true,true,false,backgroundTime);
        backgroundCanvas.Apply(il,RenderCamera(il),backgroundTime,true);
    }
    bool FinishOutput(UnityIl2CppBridge& il,void* camera,void* transform) {
        auto& self=*this;
        if (self.outputSample.pending && self.cutClock) {
            self.outputSample.pending=false;
            const auto sample=self.outputSample;
            double stamp=self.cutClock->MasterTime(il);
            if (!(stamp>=0 && std::abs(stamp-sample.request)<.25))
                stamp=il.ReadValue<double>(self.engineCamera.time,il.gcTarget(self.cameraDirector),-1.);
            if (!(stamp>=0 && std::abs(stamp-sample.request)<.25)) stamp=sample.request;
            if (!self.PresentCamera(il,camera,transform,sample.zoom,sample.depth,sample.bars,
                                    sample.scene,stamp,-1,{},true,false,true)) return false;
        }
        return true;
    }
    static void AfterCanvasUpdate(void* method) {
        auto* before=poseOwner.load(std::memory_order_acquire);
        if(before && GetCurrentThreadId()==before->poseThread && before->poseBridge)
        {
            auto& il=*before->poseBridge;
            if (before->outputSample.pending && before->cameraHandle && before->cameraTransform) {
                auto* camera=il.gcTarget(before->cameraHandle);
                auto* transform=il.gcTarget(before->cameraTransform);
                if (camera && transform) before->FinishOutput(il,camera,transform);
            }
            before->PresentMovie(il);
        }
        if (originalCanvasUpdate) originalCanvasUpdate(method);
        auto* owner=poseOwner.load(std::memory_order_acquire);
        if (owner && GetCurrentThreadId()==owner->poseThread && owner->poseBridge)
            owner->PoseBoundary(*owner->poseBridge,nullptr);
    }
    void DisconnectPoseUpdates() {
        if (poseOwner.load(std::memory_order_acquire)==this) poseOwner.store(nullptr,std::memory_order_release);
        if (canvasUpdateTarget) poseHooks.release(poseHooks.context,canvasUpdateTarget);
        if (aoTarget) poseHooks.release(poseHooks.context,aoTarget);
        canvasUpdateTarget=aoTarget=nullptr;
        poseBridge=nullptr;
        aoFrame={};
        nativeAOCalls=canvasPoseChecks=earlyPoseRepairs=0;
    }
public:
    void ConnectPoseUpdates(UnityIl2CppBridge& il,const GakuHostApi& host) {
        if (!engineLive || poseBridge || !host.queryService || host.queryService(host.hostContext,
            GAKU_SERVICE_HOOKS,1,sizeof(poseHooks),&poseHooks)!=GAKU_OK ||
            !poseHooks.acquire || !poseHooks.release) return;
        actorRuntime.Resolve(il);
        auto connect=[&](void* method,void* replacement,void** original)->void* {
            auto* address=method?*static_cast<void**>(method):nullptr;
            return address && poseHooks.acquire(poseHooks.context,address,replacement,original)==GAKU_OK?
                address:nullptr;
        };
        auto* canvas=il.FindClass("UnityEngine","Canvas");
        canvasUpdateTarget=connect(canvas?il.classGetMethod(canvas,"SendWillRenderCanvases",0):nullptr,
            reinterpret_cast<void*>(&AfterCanvasUpdate),reinterpret_cast<void**>(&originalCanvasUpdate));
        aoTarget=connect(actorRuntime.aoUpdate,reinterpret_cast<void*>(&BeforeActorAO),
            reinterpret_cast<void**>(&originalActorAO));
        poseThread=GetCurrentThreadId();
        poseBridge=&il;
        poseOwner.store(this,std::memory_order_release);
        if (actorReturnLog.write) {
            const auto msg=placementTag+" phase=pose-hooks canvas="+std::to_string(!!canvasUpdateTarget)+
                " ao="+std::to_string(!!aoTarget);
            actorReturnLog.write(actorReturnLog.context,GAKU_LOG_INFO,msg.c_str());
        }
    }
private:
    static void BeforeCameraRender(void* context, void* camera, void* method) {
        if (auto* owner = renderOwner.load(std::memory_order_acquire)) CameraWritten(owner, 2, camera);
        if (originalCameraRender) originalCameraRender(context, camera, method);
        auto* owner=renderOwner.load(std::memory_order_acquire);
        if (!owner || GetCurrentThreadId()!=owner->cameraThread.load(std::memory_order_acquire) ||
            owner->writingCamera || !owner->currentCameraValid || !owner->cameraBridge ||
            !owner->suitcaseStage || !camera || !owner->cameraHandle) return;
        auto& il=*owner->cameraBridge;
        if (camera==il.gcTarget(owner->cameraHandle) && owner->stageOutput.OriginalSuspended(il) &&
            owner->RepairDisplacedAnchor(il)) owner->RecordDisplayedPose(il);
    }

    bool ConnectCameraRender(UnityIl2CppBridge& il, const GakuHostApi& host) {
        auto* manager = il.FindClass("UnityEngine.Rendering", "RenderPipelineManager");
        auto* method = il.FindMethodWithParams(manager, "BeginCameraRendering", 2, "ScriptableRenderContext", "Camera");
        if (!method) {
            auto* pipeline = il.FindClass("UnityEngine.Rendering", "RenderPipeline");
            method = il.FindMethodWithParams(pipeline, "BeginCameraRendering", 2, "ScriptableRenderContext", "Camera");
        }
        auto* address = method ? *static_cast<void**>(method) : nullptr;
        if (!address || !host.queryService || host.queryService(host.hostContext, GAKU_SERVICE_HOOKS,
            1, sizeof(cameraHooks), &cameraHooks) != GAKU_OK || !cameraHooks.acquire || !cameraHooks.release) return false;
        if (cameraHooks.acquire(cameraHooks.context, address, reinterpret_cast<void*>(&BeforeCameraRender),
            reinterpret_cast<void**>(&originalCameraRender)) != GAKU_OK) return false;
        cameraRenderTarget = address;
        renderOwner.store(this, std::memory_order_release);
        return true;
    }

    StageLightingProbe::ActorPose ReadActorProbePose(UnityIl2CppBridge& il) const {
        if (!bound[0]) return {};
        const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
            return value.id == bound[0];
        });
        if (actor == actors.end()) return {};
        const auto at = [&](void* handle) {
            auto* transform = handle ? il.gcTarget(handle) : nullptr;
            return transform ? il.ReadValue<Vec>(getPosition, transform, {NAN,NAN,NAN})
                             : Vec{NAN,NAN,NAN};
        };
        return {actor->id, at(actor->root), at(actor->seatPelvis), at(actor->head)};
    }

    static void CameraWritten(void* context, uint32_t kind, void* rendered) {
        auto& self = *static_cast<NativePerformance*>(context);
        if (GetCurrentThreadId() != self.cameraThread.load(std::memory_order_acquire) || self.writingCamera ||
            !self.currentCameraValid || !self.cameraBridge) return;
        auto& il = *self.cameraBridge;
        auto* camera = il.gcTarget(self.cameraHandle);
        auto* transform = il.gcTarget(self.cameraTransform);
        if (kind != 2 || !rendered) return;
        if (rendered != camera) {
            if (rendered == self.stageOutput.Source(il)) ++self.sourceBegins;
            return;
        }
        if (!self.stageOutput.OriginalSuspended(il)) return;
        // CameraWritten is restricted to the Tick thread above.
        self.cameraBeginMs=GetTickCount64();
        struct CameraEndStamp {
            ULONGLONG& end;
            ~CameraEndStamp() { end=GetTickCount64(); }
        } stamp{self.cameraEndMs};
        self.PresentMovie(il);
        if (!self.FinishOutput(il,camera,transform)) return;
        if (self.engineLive && self.bindingValid && !self.engineTransport.running)
            self.PausedTranslations(il,false);
        // If another plugin owns the canvas callback, still sample at the output boundary.
        if (self.poseBridge && !self.canvasUpdateTarget) self.PoseBoundary(il,nullptr);
        const bool traceCamera=self.traceRender && self.actorReturnLog.write;
        self.FinishEngineProportions(il);
        self.RecordDisplayedPose(il);
        const double renderTime = self.lightingProbe.RecordingStage()
            ? std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() : -1.;
        const int frame = il.ReadValue<int>(self.faceProbeFrame, nullptr, -1);
        ++self.outputBegins;
        if (frame >= 0 && frame == self.lastStageRenderFrame) {
            if (++self.repeatedStageBegins == 1 && self.cameraLog.write)
                self.cameraLog.write(self.cameraLog.context, GAKU_LOG_WARNING,
                    "[GakuStage] Repeated BeginCameraRendering for Stage output in one Unity frame.");
        }
        if (frame >= 0 && frame != self.lastStageRenderFrame) {
            self.lastStageRenderFrame = frame;
            self.stageRenderFrames.fetch_add(1, std::memory_order_relaxed);
            if (self.cutClock && self.engineCamera.running && self.cameraShot>=0 &&
                size_t(self.cameraShot)<self.shots.size() && (self.cameraPoseSampleTime-self.shots[self.cameraShot].start<.05 ||
                self.shots[self.cameraShot].end-self.cameraPoseSampleTime<.05)) {
                auto& trace=self.cutTrace;
                trace.renderMaster=self.cutClock->MasterTime(il);
                trace.renderLight=self.cutClock->LightingDirectorTime(il,0);
                auto* actor=self.actorDirector?il.gcTarget(self.actorDirector):nullptr;
                trace.renderActor=actor && self.engineTransport.time?il.ReadValue<double>(self.engineTransport.time,actor,-1.):-1.;
            }
        }
        if ((!self.nativeCameraSample || self.authoredCameraSample || self.nativeHeightOnlyPose) &&
            !self.WriteCamera(il, camera, transform, self.currentCamera)) return;
        self.ShiftOutputHeight(il,transform);
        const bool projectionMatches = self.ApplyPresetProjection(il, camera);
        if (projectionMatches && std::string_view(self.presetLensSource) == "live")
            self.SyncLiveFieldOfView(il, camera);
        self.waterEffects.BeginRender();
        self.SyncCameraOverlays(il,camera,transform);
        if(self.waterEffects.HasEmitter()) self.AlignWaterEffects(il);
        if (!self.engineLive) {
            if (self.headHold.Count()) self.headHold.Apply(il);

            self.stageFace.Apply(il, self.headHold);
            self.pupilControl.ApplyBeforeRender(il);
        }
        self.ApplyLiveFaces(il);
        self.UpdateDepth(il, frame, true);
        self.backgroundCanvas.Apply(il, self.backgroundEnabled ? camera : nullptr, self.backgroundTime, true);
        const bool capturedLighting = self.lightingProbe.RecordingStage() &&
            self.lightingProbe.BeginFrame(camera, self.cameraShot, self.lightingProbeClock, self.directional.Observe(il));
        self.directional.VerifyRender(il);
        self.AimCameraSpotlights(il, camera);
        if (capturedLighting) self.lightingProbe.Corrected(self.directional.Observe(il));
        self.ReadLightShaft(il);
        auto position = il.ReadValue<Vec>(self.getPosition, transform, {NAN,NAN,NAN});
        const float expectedY=self.currentCamera.position[1]+(self.outputShifted ? self.fine.heightCm*.01f : 0.f);
        if (self.cutTrace.enabled) self.TraceCutFrame(frame,position);
        if (traceCamera) {
            const auto record=self.placementTag+" phase=camera t="+std::to_string(self.cameraPoseSampleTime)+
                " shot="+std::to_string(self.cameraShot)+" heightSource="+self.nativeHeightSource+
                " applied="+std::to_string(self.nativeHeightApplied)+" manualCm="+std::to_string(self.fine.heightCm)+
                " expectedY="+std::to_string(expectedY)+" actualY="+std::to_string(position[1]);
            self.actorReturnLog.write(self.actorReturnLog.context,GAKU_LOG_INFO,record.c_str());
        }
        if (capturedLighting)
            self.lightingProbe.RecordCameraTiming(renderTime, self.cameraPoseSampleTime, position,
                                                 self.ReadActorProbePose(il));
        const auto rotation = il.ReadValue<Quat>(self.getRotation, transform);
        const auto fov = il.ReadValue<float>(self.getFov, camera);
        float dot = 0.f;
        for (size_t axis = 0; axis < rotation.size(); ++axis) dot += rotation[axis] * self.currentCamera.rotation[axis];
        const bool lensMatches = self.presetProjectionActive ? projectionMatches : std::abs(fov - self.currentCamera.fov) < .05f;
        if (std::abs(dot) > .999f && lensMatches &&
            std::abs(position[0] - self.currentCamera.position[0]) < .002f &&
            std::abs(position[1] - expectedY) < .002f &&
            std::abs(position[2] - self.currentCamera.position[2]) < .002f) {
            ++self.cameraRenderWrites;
            self.cameraWatchdog.Written(GetTickCount64());
            if ((!self.cameraOutputLogged || self.lastLoggedNativeSample != self.nativeCameraSample) && self.cameraLog.write) {
                auto* klass = il.FindClass("UnityEngine", "Object");
                auto* id = klass ? il.classGetMethod(klass, "GetInstanceID", 0) : nullptr;
                const auto message = "[GakuStage] Separate camera output: photo=" +
                    std::to_string(il.ReadValue<int>(id, self.stageOutput.Source(il))) +
                    " stage=" + std::to_string(il.ReadValue<int>(id, camera)) +
                    " nativeBinding=" + (self.nativeCameraBinding ? "1" : "0") +
                    " nativeTimeline=" + (self.nativeCameraSample ? "1" : "0") +
                    " shot=" + std::to_string(self.cameraShot) +
                    " backgroundBound=" + (self.backgroundCanvas.Active() ? "1" : "0");
                self.cameraLog.write(self.cameraLog.context, GAKU_LOG_INFO, message.c_str());
                self.cameraOutputLogged = true;
                self.lastLoggedNativeSample = self.nativeCameraSample;
            }
        }
    }

public:
    std::string SceneDriverStatus() const {
        unsigned gaze{}, look{}, face{};
        for (const auto& lease : actorRigLeases) {
            gaze += lease.gazeDriver.changed;
            look += lease.lookAtDriver.changed;
        }
        for (const auto& driver : faceCorrections) face += driver.changed;
        return R"({"gaze":)" + std::to_string(gaze) + R"(,"lookAt":)" + std::to_string(look) +
            R"(,"faceCorrection":)" + std::to_string(face) + "}";
    }
    unsigned ActorEyeHandoffs() const {
        return static_cast<unsigned>(std::count_if(actorRigLeases.begin(), actorRigLeases.end(),
            [](const ActorRigLease& lease) { return lease.effector != nullptr; }));
    }
    unsigned ActorPhotographyGazeHandoffs() const {
        return static_cast<unsigned>(std::count_if(actorRigLeases.begin(), actorRigLeases.end(),
            [](const ActorRigLease& lease) { return lease.photographyGazeLeased; }));
    }
    size_t ActorPropsReady() const { return actorProps.Ready(); }
    std::vector<std::array<float, 6>> ActorLightBounds(UnityIl2CppBridge& il) {
        if (actors.empty() || !il.cRenderer || !il.mRendererBounds) return {};
        if (!actorBoundsChildren) {
            auto* component = il.FindClass("UnityEngine", "Component");
            actorBoundsChildren = component ? il.FindMethodWithParams(component, "GetComponentsInChildren", 2,
                                                                       "System.Type", "System.Boolean") : nullptr;
            actorBoundsType = il.typeGetObject(il.classGetType(il.cRenderer));
            actorBoundsMask = il.classGetMethod(il.cRenderer, "get_renderingLayerMask", 0);
            actorBoundsEnabled = il.classGetMethod(il.cRenderer, "get_enabled", 0);
        }
        if (!actorBoundsChildren || !actorBoundsType || !actorBoundsMask || !actorBoundsEnabled) return {};
        std::vector<std::array<float, 6>> bounds;
        bool inactive = false;
        void* args[]{actorBoundsType, &inactive};
        for (const auto& actor : actors) {
            auto* root = actor.root ? il.gcTarget(actor.root) : nullptr;
            auto* result = root ? il.Invoke(actorBoundsChildren, root, args) : nullptr;
            auto* pin = result ? il.gcNew(result, true) : nullptr;
            if (!pin) return {};
            auto** nodes = reinterpret_cast<void**>(static_cast<char*>(result) + 32);
            const auto before = bounds.size();
            for (uintptr_t i = 0, count = il.arrayLength(result); i < count; ++i) {
                auto* renderer = nodes[i];
                if (!renderer || !il.ReadBool(actorBoundsEnabled, renderer) ||
                    !(il.ReadValue<uint32_t>(actorBoundsMask, renderer) & 4))
                    continue;
                bounds.push_back(il.ReadValue<std::array<float, 6>>(il.mRendererBounds, renderer,
                                                                   {NAN, NAN, NAN, NAN, NAN, NAN}));
            }
            il.gcFree(pin);
            if (bounds.size() == before) return {};
        }
        return bounds;
    }
    size_t ActorMotionVariantsActive() const { return actorMotionVariants.Active() + actorFaceVariants.Active(); }
    auto FaceChoices(size_t slot) const { return actorFaceVariants.Choices(slot); }
    const std::wstring& FaceChoice(size_t slot) const { return selectedFaces[slot]; }
    const std::wstring& VocalFaceChoice(size_t slot) const { return nativeVocalFaces[slot]; }
    std::wstring_view BoundVocalFaceChoice(size_t slot) const {
        if (!bindingValid || !bound[slot] || boundFaces[slot] != L"auto" ||
            actorRigMotions.Status(slot) == "model_rig") return {};
        return boundVocalFaces[slot];
    }
    bool SetFaceChoice(size_t slot, const std::wstring& choice) {
        const auto choices = FaceChoices(slot);
        if (choices.empty() || (choice != L"auto" && choice != L"none" &&
            std::find(choices.begin(), choices.end(), choice) == choices.end())) return false;
        selectedFaces[slot] = choice;
        return true;
    }
    unsigned ActorPropsSampled() const { return actorProps.Sampled(); }
    unsigned ActorPropsFailed() const { return actorProps.Failed(); }
    const char* ActorPropsStatus() const { return actorProps.Status(); }
    float ActorPropLeftHandDistance() const { return actorProps.LeftHandDistance(); }
    float SuitcaseScale() const { return actorProps.SuitcaseScale(); }

    size_t NativeVocalReadyCount() const { return actorFaceVariants.NativeVocalReadyCount(); }
    bool NativeVocalReady(const GakuMotion::jsonlite::Value& profile) const {
        const auto* variants = profile.Find("actorFaceVariants");
        return !profile.BoolPath("nativeVocalSources", false) || !variants ||
            (variants->IsArray() && variants->Size() == NativeVocalReadyCount());
    }

    void BindActorRigMotions(UnityIl2CppBridge& il, const GakuMotion::jsonlite::Value& profile,
                             const std::vector<void*>& dependencies) {
        actorRigMotions.Bind(il, tracks, profile, dependencies);
        actorMotionVariants.Bind(il, tracks, profile, dependencies);
        actorFaceVariants.Bind(il, tracks, profile, dependencies, "actorFaceVariants");
        ReadVocalFaceChoices(profile);
        if (profile.BoolPath("nativeVocalSources",false) && actorReturnLog.write) {
            const auto* entries = profile.Find("actorFaceVariants");
            const size_t expected = entries && entries->IsArray() ? entries->Size() : 0;
            if (expected) {
                const auto message = "[GakuStage] native vocal motion variants ready=" +
                    std::to_string(NativeVocalReadyCount()) + "/" + std::to_string(expected) +
                    " timeline=" + profile.StringPath("timeline","") + " offlineWeights=0";
                actorReturnLog.write(actorReturnLog.context, NativeVocalReady(profile) ? GAKU_LOG_INFO : GAKU_LOG_WARNING,
                                     message.c_str());
            }
        }
    }

    void ReadVocalFaceChoices(const GakuMotion::jsonlite::Value& profile) {
        nativeVocalFaces = {};
        if (const auto* choices = profile.Find("vocalFaceChoices"); choices && choices->IsArray()) {
            for (size_t slot = 0; slot < nativeVocalFaces.size() && slot < choices->Size(); ++slot) {
                const auto* entry = choices->At(slot);
                if (!entry || !entry->IsString()) continue;
                const auto name = entry->AsString("");
                const std::wstring code(name.begin(), name.end());
                const auto available = FaceChoices(slot);
                if (code == L"none" || std::find(available.begin(), available.end(), code) != available.end())
                    nativeVocalFaces[slot] = code;
            }
        }
    }
    bool IsBoundActor(size_t slot, int id) const { return id && bindingValid && bound[slot] == id; }

    std::string ActorCharacterCode(int id) const {
        const auto actor = std::find_if(actors.begin(), actors.end(),
            [&](const Actor& value) { return value.id == id; });
        if (actor == actors.end()) return {};
        if (!actor->character.empty()) return actor->character;
        const auto end = actor->label.find(L" | ");
        auto name = actor->label.substr(0, end);
        if (const auto prefix = name.find(L"chr_"); prefix != std::wstring::npos)
            name = name.substr(prefix + 4, 4);
        if (name.size() != 4 || !std::all_of(name.begin(), name.end(),
                [](wchar_t c) { return c >= L'a' && c <= L'z'; })) return {};
        std::string code;
        for (wchar_t letter : name) code.push_back(static_cast<char>(letter));
        return code;
    }

    std::string CameraHeightPoseSamples() const {
        if (!currentCameraValid) return "null";
        const auto poseJson = [](const CameraPose& pose, bool available) -> std::string {
            if (!available) return "null";
            const auto arrayJson = [](const auto& values) {
                std::string result = "[";
                for (size_t i = 0; i < values.size(); ++i) {
                    if (i) result += ",";
                    result += std::isfinite(values[i]) ? std::to_string(values[i]) : "null";
                }
                return result + "]";
            };
            return R"({"position":)" + arrayJson(pose.position) +
                R"(,"rotation":)" + arrayJson(pose.rotation) + "}";
        };
        return R"({"time":)" + std::to_string(cameraPoseSampleTime) +
            R"(,"shot":)" + std::to_string(cameraShot) +
            R"(,"nativeHeightSource":")" + nativeHeightSource + "\"" +
            R"(,"nativeHeightApplied":)" + (nativeHeightApplied ? "true" : "false") +
            R"(,"nativeHeightSlot":)" + std::to_string(nativeHeightBinding.slot) +
            R"(,"brain":)" + poseJson(sampledBrainPose, nativeCameraSample) +
            R"(,"authored":)" + poseJson(sampledAuthoredPose, sampledAuthoredPoseValid) +
            R"(,"selected":)" + poseJson(currentCamera, true) + "}";
    }

    void SetExternalScaleReader(void* context, float (*reader)(void*, int)) {
        if (context == externalScaleContext && reader == externalScaleReader) return;
        externalScaleContext = context;
        externalScaleReader = reader;
        for (auto& actor : actors) actor.modelScaleBase = 0.f;
        probeTicks = 0;
    }
    bool SetModelScale(int slot, int actor, float percent) {
        const auto model = BoundModelScale(static_cast<size_t>(slot));
        if (!model || model->actor != actor || !std::isfinite(percent)) return false;
        if (percent == 0.f) {
            SetActorProportionEnabled(true, slot);
            return true;
        }
        if (percent < model->Minimum() || percent > model->Maximum()) return false;
        manualScale[slot] = {actor, model->controller, percent};
        InvalidateScale(slot);
        return true;
    }
    std::string ModelScaleStatus(int slot) const {
        const auto model = BoundModelScale(static_cast<size_t>(slot));
        if (!model) return "null";
        const auto& lease = engineScales[slot];
        // Return the applied size even during a fade or after a failed
        // write. The limits constrain manual edits only.
        const float factor = lease.proportionBone && lease.id == model->actor ? lease.proportionFactor : 1.f;
        return R"({"actor":)" + std::to_string(model->actor) +
            R"(,"percent":)" + std::to_string(100.f * model->base * factor) +
            R"(,"manual":)" + (manualScale[slot].Matches(*model) ? "true" : "false") +
            R"(,"min":)" + std::to_string(model->Minimum()) +
            R"(,"max":)" + std::to_string(model->Maximum()) + "}";
    }
    void SetActorProportionEnabled(bool value, int slot = -1) {
        auto enabled = actorProportionEnabled;
        if (slot < 0) enabled.fill(value);
        else if (static_cast<size_t>(slot) < enabled.size()) enabled[slot] = value;
        else return;
        for (size_t i = 0; i < enabled.size(); ++i) {
            if ((slot < 0 || static_cast<size_t>(slot) == i) && manualScale[i].percent > 0.f) {
                manualScale[i] = {};
                InvalidateScale(i);
            }
        }
        if (actorProportionEnabled != enabled) { lastActorSample.reset(); nextPlacementLog=-1; lateSamples=0; renderedAt=-100.; }
        actorProportionEnabled = enabled;
    }
    bool SetCameraFine(std::string_view field,double value) {
        if (!std::isfinite(value)) return false;
        if (field=="cameraHeightCm" && std::abs(value)<=100.) fine.heightCm=float(value);
        else if (field=="cameraMagnification" && value>=.5 && value<=2.) fine.zoom=float(value);
        else if (field=="cameraFocusM" && std::abs(value)<=5.) fine.focusM=float(value);
        else if (field=="cameraBlur" && value>=0. && value<=2.) fine.spread=float(value);
        else return false;
        return true;
    }
    void ResetCameraFine() { fine={}; }
    std::string CameraFineJson() const {
        return R"({"cameraHeightCm":)" + std::to_string(fine.heightCm) +
            R"(,"cameraMagnification":)" + std::to_string(fine.zoom) +
            R"(,"cameraFocusM":)" + std::to_string(fine.focusM) +
            R"(,"cameraBlur":)" + std::to_string(fine.spread) +
            R"(,"stack":)" + (lightingProbe.HasStageDepth() ? "true}" : "false}");
    }
    void SetNativeCameraHeightEnabled(bool value) {
        nativeCameraHeightEnabled = value;
    }
    // Route by Live capability. A disabled slot or an unbound actor must
    // never silently switch the camera to another compensation policy.
    bool NativeCameraHeightEnabled() const { return nativeCameraHeightEnabled && !actorProportion.Ready(); }
    bool UseNativeCameraHeight() const { return NativeCameraHeightEnabled(); }
    bool ActorProportionReady(size_t slot) const {
        return actorProportion.Ready() &&
            (proportionAllSlots || static_cast<int>(slot) == actorProportion.slot ||
             (slot < unitProportionScales.size() && unitProportionScales[slot] > 0.f));
    }
    std::string ActorProportionStatus(int requestedSlot = -1) const {
        const auto slot = static_cast<size_t>(requestedSlot < 0 ? actorProportion.slot : requestedSlot);
        if (slot >= placementLeases.size() || !ActorProportionReady(slot)) return "null";
        const auto& lease = engineLive ? engineScales[slot] : placementLeases[slot];
        const float scale = slot < unitProportionScales.size() && unitProportionScales[slot] > 0.f
            ? unitProportionScales[slot] : actorProportion.referenceScale;
        return R"({"slot":)" + std::to_string(slot) +
            R"(,"enabled":)" + (actorProportionEnabled[slot] ? "true" : "false") +
            R"(,"active":)" + (lease.proportionBone ? "true" : "false") +
            R"(,"factor":)" + std::to_string(lease.proportionFactor) +
            R"(,"lateOverrides":)" + std::to_string(lease.lateOverrides) +
            R"(,"referenceScale":)" + std::to_string(scale) +
            R"(,"wholePerformance":)" + (actorProportion.WholePerformance() ? "true" : "false") +
            R"(,"allSlots":)" + (proportionAllSlots ? "true" : "false") +
            R"(,"referenceCharacter":")" + proportionReferenceCharacter + R"("})";
    }

    std::string InspectActorParameters(UnityIl2CppBridge& il, int actorId, const StageSkeletonProbe& skeleton) const {
        std::string json = "[";
        for (const auto& actor : actors) {
            if (actorId && actor.id != actorId) continue;
            if (json.size() > 1) json += ',';
            const auto slot = std::find(bound.begin(), bound.end(), actor.id);
            const bool isBound = slot != bound.end();
            const auto index = static_cast<size_t>(slot - bound.begin());
            auto* director = isBound && actorDirector ? il.gcTarget(actorDirector) : nullptr;
            auto* directorClass = director ? il.FindClass("UnityEngine.Playables", "PlayableDirector") : nullptr;
            auto* getBinding = directorClass ? il.classGetMethod(directorClass, "GetGenericBinding", 1) : nullptr;
            auto* track = isBound && tracks[index] ? il.gcTarget(tracks[index]) : nullptr;
            void* args[]{track};
            auto* target = director && track ? il.Invoke(getBinding, director, args) : nullptr;
            auto* player = actor.player ? il.gcTarget(actor.player) : nullptr;
            json += "{\"id\":" + std::to_string(actor.id) +
                ",\"actorsAdded\":" + (actor.actorsAdded ? "true" : "false") +
                ",\"slot\":" + (isBound ? std::to_string(index) : "null") +
                ",\"timelineBindingMatchesPlayer\":" + (target && player ? (target == player ? "true" : "false") : "null") +
                ",\"physicsDriver\":" + ExternalPackages::JsonString(ActorPhysicsDriver(index)) +
                ",\"stageIkOverrideBound\":" + (isBound && stageIkControllers[index] ? "true" : "false") +
                ",\"proportion\":" + (isBound ? ActorProportionStatus(static_cast<int>(index)) : "null") +
                ",\"props\":" + (isBound ? actorProps.InspectSlot(il, index) : "[]") +
                ",\"parameters\":" + ReadStageActorParameters(il,
                    actor.controller ? il.gcTarget(actor.controller) : nullptr,
                    actor.animation ? il.gcTarget(actor.animation) : nullptr,
                    actor.root ? il.gcTarget(actor.root) : nullptr, &skeleton) + '}';
        }
        return json + ']';
    }
    bool ArmInitialResetComparison(int actor, bool skip) {
        if (std::find(bound.begin(), bound.end(), actor) != bound.end() ||
            std::none_of(actors.begin(), actors.end(), [&](const Actor& value) {
                return value.id == actor && (!skip || value.actorsAdded);
            })) return false;
        initialResetComparison = {};
        initialResetComparison.actor = actor;
        initialResetComparison.skip = skip;
        return true;
    }
    std::string InitialResetComparisonReport() const {
        const auto& trial = initialResetComparison;
        const auto snapshot = [](const std::string& value) { return value.empty() ? std::string("null") : value; };
        return std::string(R"({"actor":)") + std::to_string(trial.actor) +
            R"(,"skip":)" + (trial.skip ? "true" : "false") +
            R"(,"complete":)" + (trial.complete ? "true" : "false") +
            R"(,"beforeBinding":)" + snapshot(trial.beforeBinding) +
            R"(,"afterBinding":)" + snapshot(trial.afterBinding) +
            R"(,"beforeTimeline":)" + snapshot(trial.beforeTimeline) +
            R"(,"afterTimeline":)" + snapshot(trial.afterTimeline) +
            R"(,"beforeReset":)" + snapshot(trial.beforeReset) +
            R"(,"afterReset":)" + snapshot(trial.afterReset) + '}';
    }
    void SetActorRigDiagnostic(size_t slot, bool authored) { forceAuthoredMotion[slot] = authored; }
    bool ActorRigDiagnostic(size_t slot) const { return forceAuthoredMotion[slot]; }
    const char* ActorPhysicsDriver(size_t slot) const {
        if(slot>=bound.size() || !bindingValid || !bound[slot]) return "idle";
        if (engineLive) return engineTransport.started ? "native" : "idle";
        return photographyPlayback.Driver(bound[slot],drivingPlayers);
    }
    const char* ActorPhysicsHandoffStatus(size_t slot) const {
        if (engineLive && slot < bound.size() && bound[slot]) return engineTransport.started ? "engine" : "pending";
        switch (actorPhysicsHandoffs[slot]) {
            case PhysicsHandoff::Pending: return "awaiting_first_bound_pose";
            case PhysicsHandoff::Initialized: return "native_reset_invoked_after_bound_pose";
            case PhysicsHandoff::Unavailable: return "target_rig_contract_unavailable";
            case PhysicsHandoff::Failed: return "native_reset_rejected";
            case PhysicsHandoff::SkippedForComparison: return "native_reset_skipped_for_comparison";
            default: return "idle";
        }
    }
    const char* ActorRigMotionStatus(size_t slot) const { return actorRigMotions.Status(slot); }
    const std::string& ActorRigMotionDetail(size_t slot) const { return actorRigMotions.Detail(slot); }
    unsigned PausedHeadsHeld() const { return headHold.Count(); }
    size_t ActorLightAnchorsReady() const {
        return std::count_if(actorLightAnchors.begin(), actorLightAnchors.end(),
                             [](const auto& anchor) { return anchor.target != nullptr; });
    }
    size_t ActorLightAnchorsFollowing() const {
        return std::count_if(actorLightAnchors.begin(), actorLightAnchors.end(),
                             [&](const auto& a) { return a.moved || (std::isfinite(a.headPositionOffsetY) &&
                                  (alignedHeadMask & (1u<<a.slot))); });
    }
    size_t HeadLightSourcesBound() const {
        return std::count_if(actorLightAnchors.begin(), actorLightAnchors.end(),
                             [](const auto& anchor) { return anchor.headConstraint.Bound(); });
    }
    size_t ActorLightLookAtReady() const { return actorLightLookAt.Ready(); }
    size_t ActorLightLookAtFollowing() const { return actorLightLookAt.Following(); }
    unsigned ActorLightLookAtFailures() const { return actorLightLookAt.Failures(); }
    bool SyncActorLightAnchors(UnityIl2CppBridge& il, bool enabled) {
        alignedHeadMask=0;
        if (actorLightLookAt.Ready()) {
            std::array<void*, nativeActorSlots> heads{};
            if (enabled && bindingValid) {
                for (const auto& actor : actors) {
                    if (!actor.head) continue;
                    for (size_t slot = 0; slot < bound.size(); ++slot)
                        if (actor.id == bound[slot] && !virtualCast.Foreign(slot)) heads[slot] = il.gcTarget(actor.head);
                }
            }
            actorLightLookAt.Update(il, heads);
        }
        bool changed = false;
        for (auto& anchor : actorLightAnchors) {
            auto* target = anchor.target ? il.gcTarget(anchor.target) : nullptr;
            if (!target) continue;
            if (virtualCast.Foreign(anchor.slot)) {anchor.moved=false;continue;}
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& candidate) {
                return enabled && bindingValid && candidate.id == bound[anchor.slot];
            });
            if (actor == actors.end()) {
                changed |= anchor.moved;
                RestoreActorLightAnchor(il, anchor);
                continue;
            }
            auto* root = actor->root ? il.gcTarget(actor->root) : nullptr;
            void* source = anchor.path.size() == 1 ? root : nullptr;
            // These cues author against the moving virtual actor root.
            // The photography controller root holds the layout while Root_Body/Move carries the choreography.
            if (source && (actorLightMovementSlots & (1u << anchor.slot)) && actor->movementRoot)
                if (auto* move = il.gcTarget(actor->movementRoot)) source = move;
            bool projectHips = false;
            if (anchor.path.size() == 2) {
                const auto& bone = anchor.path.back();
                if (bone == L"Head" && actor->head) source = il.gcTarget(actor->head);
                projectHips = bone == L"Hips-PosXZ";
                if ((bone == L"LeftHand" || bone == L"RightHand" || projectHips) && root &&
                    actorLightAnimatorType && actorLightFindAnimator && actorLightGetBone) {
                    auto* owner = il.Invoke(il.mComponentGetGo, root);
                    void* animatorType[]{actorLightAnimatorType};
                    auto* animator = owner ? il.Invoke(actorLightFindAnimator, owner, animatorType) : nullptr;
                    int index = projectHips ? 0 : bone == L"LeftHand" ? 17 : 18;
                    void* boneArgs[]{&index};
                    if (animator) source = il.Invoke(actorLightGetBone, animator, boneArgs);
                }
            }
            if (!source) {
                changed |= anchor.moved;
                RestoreActorLightAnchor(il, anchor);
                continue;
            }
            auto position = il.ReadValue<Vec>(getPosition, source, {NAN,NAN,NAN});
            if (std::isfinite(anchor.headPositionOffsetY) && actorLightSetPosition) {
                // The native head attachment follows translation without inheriting bone rotation.
                position[1] += anchor.headPositionOffsetY;
                if (!std::all_of(position.begin(), position.end(), [](float x) { return std::isfinite(x); })) continue;
                const bool native=virtualCast.Ready(il,anchor.slot) &&
                    anchor.headConstraint.Native(il,source,anchor.headPositionOffsetY);
                if (virtualCast.Foreign(anchor.slot)) {anchor.moved=false;continue;}
                if (!native || anchor.headConstraint.Bound())
                    anchor.headConstraint.Sync(il,source,anchor.headPositionOffsetY);
                const auto actual = il.ReadValue<Vec>(getPosition, target, {NAN,NAN,NAN});
                const float distance = std::hypot(actual[0] - position[0], actual[1] - position[1], actual[2] - position[2]);
                if (distance <= 0.0001f) {
                    if (native) anchor.moved=false;
                    alignedHeadMask|=1u<<anchor.slot;
                    continue;
                }
                // A seek, cut or new performer can precede Unity's constraint pass.
                void* args[]{position.data()};
                if (il.InvokeSetter(actorLightSetPosition, target, args)) {
                    ++headCorrections;
                    changed=true;
                    anchor.moved=!native;
                }
                continue;
            }
            auto rotation = il.ReadValue<Quat>(getRotation, projectHips ? root : source, {NAN,NAN,NAN,NAN});
            if (projectHips) {
                const auto rootPosition = il.ReadValue<Vec>(getPosition, root, {NAN,NAN,NAN});
                position[1] = rootPosition[1] + anchor.localPosition[1];
            }
            if (!std::all_of(position.begin(), position.end(), [](float x) { return std::isfinite(x); }) ||
                !std::all_of(rotation.begin(), rotation.end(), [](float x) { return std::isfinite(x); })) continue;
            const auto actual = il.ReadValue<Vec>(getPosition, target, {NAN,NAN,NAN});
            const auto actualRotation = il.ReadValue<Quat>(getRotation, target, {NAN,NAN,NAN,NAN});
            const float distance = std::hypot(actual[0] - position[0], actual[1] - position[1], actual[2] - position[2]);
            if (distance <= 0.0001f && NativeDirectionalLighting::SameRotation(actualRotation, rotation)) {
                // A parent anchor may already have carried this transform to the desired pose.
                anchor.moved = true;
                continue;
            }
            void* args[]{position.data(), rotation.data()};
            if (il.InvokeSetter(setPose, target, args)) changed = anchor.moved = true;
        }
        return changed;
    }
    bool ArmFaceProbe(int actor, unsigned frames) {
        if (!actor || !faceProbeFrame || !ActorsActive() ||
            std::find(bound.begin(), bound.end(), actor) == bound.end()) return false;
        faceProbe = {};
        faceProbe.actor = actor;
        faceProbe.framesLeft = std::clamp(frames, 1u, 180u);
        return true;
    }
    bool FaceProbePending() const { return faceProbe.actor && (faceProbe.framesLeft || faceProbe.frame >= 0); }
    std::string FaceProbeReport() const {
        return std::string(R"({"actor":)") + std::to_string(faceProbe.actor) +
            R"(,"framesLeft":)" + std::to_string(faceProbe.framesLeft) +
            R"(,"timelineSamples":)" + std::to_string(faceProbe.timelineSamples) +
            R"(,"evaluationChanges":)" + std::to_string(faceProbe.evaluatedChanges) +
            R"(,"evaluationMaxDelta":)" + std::to_string(faceProbe.evaluationDelta) +
            R"(,"photographySamples":)" + std::to_string(faceProbe.photoSamples) +
            R"(,"photographyChanges":)" + std::to_string(faceProbe.photoChanges) +
            R"(,"returnedToPreTimeline":)" + std::to_string(faceProbe.returnedToPreTimeline) +
            R"(,"photographyMaxDelta":)" + std::to_string(faceProbe.photographyDelta) + "}";
    }
    static float FaceProbeDelta(const std::vector<float>& a, const std::vector<float>& b) {
        if (a.empty() || a.size() != b.size()) return -1.f;
        float delta = -1.f;
        for (size_t i = 0; i < a.size(); ++i)
            if (std::isfinite(a[i]) && std::isfinite(b[i])) delta = std::max(delta, std::abs(a[i] - b[i]));
        return delta;
    }
    void AfterNativeActorUpdate(UnityIl2CppBridge& il, void* controller, bool paused,
                                const ActorSlotSwitches& freezeHead, const ActorSlotSwitches& holdPupils) {
        if (!bindingValid || !controller) return;
        if (engineLive) {
            for (const auto& actor:actors)
                if (actor.controller && il.gcTarget(actor.controller)==controller)
                {
                    stageFace.HoldNativeScene(il,actor.id,controller);
                    ApplyLiveFaces(il,actor.id);
                }
            if (paused && !engineTransport.running) PausedTranslations(il,false,controller);
            if (engineTransport.running) {
                for (const auto& a:actors) {
                    if (!a.controller || il.gcTarget(a.controller)!=controller) continue;
                    const auto slot=std::find(bound.begin(),bound.end(),a.id);
                    if (slot!=bound.end() && ScaleEnabled(slot-bound.begin()))
                        UpdateEngineProportions(il,proportionTime,slot-bound.begin());
                    break;
                }
            }
            return;
        }
        for (const auto& actor : actors) {
            if (!actor.controller || il.gcTarget(actor.controller) != controller) continue;
            const auto slot = static_cast<size_t>(std::find(bound.begin(), bound.end(), actor.id) - bound.begin());
            if (slot == bound.size()) return;
            const bool holdFace = paused && freezeHead[slot];
            if (!holdFace && faceProbe.actor == actor.id && faceProbe.frame >= 0) {
                const int frame = il.ReadValue<int>(faceProbeFrame, nullptr, -1);
                if (frame >= faceProbe.frame && frame - faceProbe.frame <= 1) {
                    const auto current = headHold.ReadFaceWeights(il, actor.root ? il.gcTarget(actor.root) : nullptr);
                    const auto delta = FaceProbeDelta(faceProbe.after, current);
                    if (delta >= 0.f) {
                        ++faceProbe.photoSamples;
                        faceProbe.photoChanges += delta > 0.01f;
                        const auto restored = FaceProbeDelta(faceProbe.before, current);
                        faceProbe.returnedToPreTimeline += delta > 0.01f && restored >= 0.f && restored <= 0.01f;
                        faceProbe.photographyDelta = std::max(faceProbe.photographyDelta, delta);
                    }
                }
                faceProbe.frame = -1;
            }
            if (holdFace) headHold.Apply(il, actor.id);
            ApplyLiveFaces(il, actor.id);
            stageFace.Apply(il, headHold, actor.id, controller);
            if (holdPupils[slot]) pupilControl.ApplyBeforeRender(il, actor.id);
            actorRuntime.RefreshAO(il,controller);
            return;
        }
    }
    std::string SceneFaceOwnershipStatus() const { return stageFace.Status(); }
    size_t LiveFaceWeightCount() const { size_t count = 0;
        for (const auto& face : liveFaces) count += face.weights.size();
        return count; }
    unsigned PupilLateWrites() const { return pupilControl.LateWrites(); }
    float PupilMaxLateDegrees() const { return pupilControl.MaxLateDegrees(); }
    bool ActorRigAvailable(size_t slot, int id) const {
        return forceAuthoredMotion[slot] || actorRigMotions.AllowsModelRig(slot) || std::none_of(actors.begin(), actors.end(),
            [&](const Actor& actor) { return actor.id == id && actor.actorsAdded; });
    }

    void BindActorProps(UnityIl2CppBridge& il, const GakuMotion::jsonlite::Value& profile,
                        const std::vector<void*>& dependencies) {
        auto* director = actorDirector ? il.gcTarget(actorDirector) : nullptr;
        auto* owner = director ? il.Invoke(il.mComponentGetGo, director) : nullptr;
        auto* anchor = owner && getTransform ? il.Invoke(getTransform, owner) : nullptr;
        const int scene = owner ? il.ReadSceneHandle(owner) : 0;
        auto* transformClass = il.FindClass("UnityEngine", "Transform");
        auto* parent = transformClass ? il.classGetMethod(transformClass, "get_parent", 0) : nullptr;
        actorProps.Bind(il, profile, anchor, dependencies, [&](const GakuMotion::jsonlite::Value& path) -> void* {
            if (!scene || !parent || !path.IsArray() || !path.Size() || path.Size() > 32) return nullptr;
            void* result = nullptr;
            bool ambiguous = false;
            Visit(il, transformClass, scene, [&](void* transform, void*) {
                auto* node = transform;
                for (auto it = path.arrayItems.rbegin(); it != path.arrayItems.rend(); ++it) {
                    auto* go = node ? il.Invoke(il.mComponentGetGo, node) : nullptr;
                    const auto part = it->AsString("");
                    if (!go || part.empty() || Name(il, go) != std::wstring(part.begin(), part.end())) return;
                    node = il.Invoke(parent, node);
                }
                if (!node) {
                    ambiguous |= result != nullptr;
                    result = transform;
                }
            }, true);
            return ambiguous ? nullptr : result;
        });
        actorProps.SetManualConstraints(engineLive);
    }

    bool ActorPropsReady(size_t slot) const { return actorProps.SlotReady(slot); }
    bool SelectActorDropProp(size_t slot, const std::string& choice) {
        if (!actorProps.SelectDrop(slot,choice)) return false;
        propClock.active=false;
        return true;
    }
    std::string ActorDropPropState(size_t slot) const { return actorProps.DropState(slot); }
private:
    // A single native director advances the entire cast. Apply per-clip
    // offsets, weights and attachment rules only in NativeActorProps::Tick.
    struct PropClock {
        ActorSlotSwitches slots{};
        std::array<int,nativeActorSlots> cast{};
        int frame{-1};
        double requested{}, sampled{-1.}, segmentStart{}, segmentLength{};
        unsigned samples{}, missed{};
        bool active{};
    } propClock;
    double PropPoseTime(UnityIl2CppBridge& il,double requested) const {
        auto* d=actorDirector?il.gcTarget(actorDirector):nullptr;
        if (!d || !engineTransport.started || !engineTransport.time) return requested;
        const double actual=il.ReadValue<double>(engineTransport.time,d,NAN);
        // HIF exposes a segment-local director time, but props occupy consecutive clips.
        if (!std::isfinite(actual) || actual<0. ||
            (propClock.segmentLength>0. && actual>=propClock.segmentLength)) return requested;
        const double stamp=propClock.segmentStart+actual;
        return std::abs(stamp-requested)<=.25 ? stamp:requested;
    }
    void FlushPoseProp(UnityIl2CppBridge& il,int frame) {
        auto& c=propClock;
        if (!c.active || !bindingValid || !engineTransport.running || !engineLive ||
            c.cast!=bound || frame<0 || c.frame==frame) return;
        c.frame=frame;
        c.sampled=PropPoseTime(il,c.requested);
        ++c.samples;
        SampleActorProps(il,true,c.slots,c.sampled);
        if (waterEffects.HasEmitter()) AlignWaterEffects(il);
        if (actorReturnLog.write && (c.samples<=3 || c.samples%180==0)) {
            const auto msg=placementTag+" phase=prop-pose frame="+std::to_string(frame)+
                " stageTime="+std::to_string(c.requested)+" actorTime="+std::to_string(c.sampled)+
                " samples="+std::to_string(c.samples)+" fallback="+std::to_string(c.missed)+
                " status="+actorProps.Status();
            actorReturnLog.write(actorReturnLog.context,GAKU_LOG_INFO,msg.c_str());
        }
    }
public:
    void TickActorProps(UnityIl2CppBridge& il, bool enabled, const ActorSlotSwitches& enabledSlots,
                        double seconds,double segmentStart=0.,double segmentLength=0.,bool seek=false) {
        auto& c=propClock;
        bool sync=false;
        if (engineLive && enabled && bindingValid && actorProps.Ready()) {
            for (size_t i=0;i<bound.size();++i)
                if (bound[i] && enabledSlots[i] && actorProps.SlotReady(i)) {sync=true; break;}
        }
        const int frame=sync && faceProbeFrame ? il.ReadValue<int>(faceProbeFrame,nullptr,-1):-1;
        const bool running=sync && engineTransport.running;
        const bool defer=running && c.active && !seek && frame>=0 && canvasUpdateTarget && canvasPoseChecks &&
            c.slots==enabledSlots && c.cast==bound && c.segmentStart==segmentStart &&
            c.segmentLength==segmentLength && c.frame>=0 && frame>=c.frame && frame-c.frame<=1;
        c.active=running;
        c.requested=seconds;
        c.slots=enabledSlots;
        c.cast=bound;
        c.segmentStart=segmentStart;
        c.segmentLength=segmentLength;
        if (defer) return;
        // Bind, toggle, pause, seek and unavailable canvas must work without a render callback.
        if (running && c.frame>=0 && frame-c.frame>1) ++c.missed;
        c.frame=frame;
        c.sampled=sync && !seek?PropPoseTime(il,seconds):seconds;
        SampleActorProps(il,enabled,enabledSlots,c.sampled);
    }
private:
    void SampleActorProps(UnityIl2CppBridge& il, bool enabled, const ActorSlotSwitches& enabledSlots, double seconds) {
        auto cast = enabled && bindingValid ? bound : std::array<int, nativeActorSlots>{};
        std::array<NativeActorProps::Normalization, nativeActorSlots> normalizations{};
        for (size_t slot = 0; slot < normalizations.size(); ++slot) {
            if (!enabledSlots[slot]) cast[slot] = 0;
            if (!cast[slot]) continue;
            const auto& lease = engineLive ? engineScales[slot] : placementLeases[slot];
            if (lease.id != bound[slot] || !lease.proportionBone || lease.proportionFactor == 1.f) continue;
            auto* bone = il.gcTarget(lease.proportionBone);
            if (!bone) continue;
            const auto pivot = il.ReadValue<Vec>(getPosition, bone, {NAN, NAN, NAN});
            if (std::all_of(pivot.begin(), pivot.end(), [](float value) { return std::isfinite(value); }))
                normalizations[slot] = {pivot, lease.proportionPlacementOffset, lease.proportionFactor, bone, engineLive};
        }
        actorProps.Tick(il, RenderCamera(il), cast,
                        seconds, normalizations, [&](int id) {
            auto it = std::find_if(actors.begin(), actors.end(), [&](const Actor& actor) { return actor.id == id; });
            if (it == actors.end() || !it->root) return std::pair<void*, void*>{};
            return std::pair{il.gcTarget(it->root), it->controller ? il.gcTarget(it->controller) : nullptr};
        });
    }

public:
    float ActorSweatValue() const { return activeSweat; }
    float ActorSweatValue(size_t slot) const { return actorSweat[slot].observed; }
    double ExclusiveFrom() const {return ExclusiveStart();}
    double ExclusiveUntil() const {return ExclusiveEnd();}
    unsigned ExclusiveUnit() const {return exclusiveUnit;}
    unsigned PanoramaMask() const {return panoramaMask;}
    unsigned PanoramaChoice() const {return panoramaChoice;}
    unsigned PanoramaActive() const {return panoramaActive;}
    bool PanoramaForced() const {return panoramaForced;}
    bool SelectPanorama(unsigned choice) {
        if(choice>panorama.size() || (choice && !(panoramaMask & (1u<<(choice-1))))) return false;
        panoramaChoice=choice;
        return true;
    }
    void AlignWaterEffects(UnityIl2CppBridge& il) {
        waterEffects.Align(il,actorProps.Watergun(il));
    }
    void SampleWaterEffects(UnityIl2CppBridge& il,double time,bool effects,bool seek) {
        waterEffects.Sample(il,time,effects,seek,overlayLastActive && CameraActive());
    }
    std::string WaterEffectStatus() const {return waterEffects.Status();}
    size_t CameraOverlayCount() const {return cameraOverlays.size();}
    size_t CameraOverlayActive() const {return overlayLastActive;}
    uint64_t CameraOverlayPlacements() const {return overlayCorrections;}
    uint64_t CameraOverlaySyncs() const {return overlaySynced;}
    size_t SweatParticleSources() const { return sweatParticles.Ready(); }
    size_t SweatParticleSourcesFollowing() const { return sweatParticles.Following(); }
    void SyncSweatParticles(UnityIl2CppBridge& il, bool enabled) {
        if (!sweatParticles.Ready()) return;
        std::array<void*, nativeActorSlots> roots{}, heads{};
        if (enabled && bindingValid) {
            for (size_t slot = 0; slot < bound.size(); ++slot) {
                if (!bound[slot]) continue;
                const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& item) { return item.id == bound[slot]; });
                if (actor == actors.end() || !actor->root) continue;
                roots[slot] = il.gcTarget(actor->root);
                heads[slot] = actor->head ? il.gcTarget(actor->head) : nullptr;
            }
        }
        sweatParticles.Update(il, roots, heads);
    }
    unsigned ActorSweatOverrides(size_t slot) const { return actorSweat[slot].overriddenWrites; }
    bool ActorSweatReady() const { return sweatType && sweatSetterAddress; }
    bool ActorSweatReady(size_t slot) const { return ActorSweatReady() && actorSweat[slot].curve.HasKeys(); }

    void TickActorSweat(UnityIl2CppBridge& il, const GakuHostApi& host, bool enabled,
                       const ActorSlotSwitches& enabledSlots, double seconds) {
        if (!sweatType) return;
        if (!sweatSetterAddress && !ConnectSweatSetter(il, host)) {
            Release(il, sweatType);
            return;
        }
        sweatOwner = this;
        activeSweat = -1.f;
        std::array<void*, nativeActorSlots> targets{};
        for (size_t index = 0; index < actorSweat.size(); ++index) {
            auto& slot = actorSweat[index];
            slot.observed = -1.f;
            if (!slot.curve.HasKeys()) continue;
            const int id = enabled && bindingValid && enabledSlots[index] ? bound[index] : 0;
            const auto actor = std::find_if(actors.begin(), actors.end(), [id](const Actor& item) { return item.id == id; });
            auto* root = id && actor != actors.end() && actor->root ? il.gcTarget(actor->root) : nullptr;
            auto* owner = root ? il.Invoke(il.mComponentGetGo, root) : nullptr;
            void* componentArgs[]{il.gcTarget(sweatType)};
            auto* current = owner && componentArgs[0] ? il.Invoke(sweatGetComponent, owner, componentArgs) : nullptr;
            if (current && std::find(targets.begin(), targets.begin() + index, current) == targets.begin() + index)
                targets[index] = current;
            if (slot.target && targets[index] != il.gcTarget(slot.target))
                RestoreSweat(il, slot);
        }
        // Release old owners before capturing any new baseline when performers change slots.
        for (size_t index = 0; index < actorSweat.size(); ++index) {
            auto& slot = actorSweat[index];
            auto* current = targets[index];
            if (!current) continue;
            float observed = il.ReadValue<float>(sweatGet, current, NAN);
            if (!std::isfinite(observed)) continue;
            if (!slot.target) {
                if (!(slot.target = il.gcNew(current, false))) continue;
                slot.previous = observed;
            }
            if (std::isfinite(slot.written) && observed != slot.written) slot.previous = observed;
            auto weight = slot.curve.Sample(seconds);
            slot.desired = weight;
            if (std::isfinite(weight) && observed != weight) {
                void* args[]{&weight};
                writingSweat = true;
                const bool applied = il.InvokeSetter(sweatSet, current, args);
                writingSweat = false;
                if (!applied) continue;
                observed = il.ReadValue<float>(sweatGet, current, NAN);
                slot.written = observed;
            }
            if (std::isfinite(observed)) {
                slot.observed = observed;
                if (activeSweat < 0.f) activeSweat = observed;
            }
        }
    }

    bool HifActorReady() const {
        return actorDirector && std::all_of(hifMotionTracks.begin(), hifMotionTracks.end(),
            [](void* track) { return track != nullptr; });
    }

    bool SelectHifMotion(UnityIl2CppBridge& il, size_t index) {
        if (!HifActorReady() || index >= hifMotionTracks.size()) return false;
        auto* source = il.gcTarget(hifMotionTracks[index]);
        if (!source) return false;
        if (tracks[0] && il.gcTarget(tracks[0]) == source) return true;
        auto* replacement = il.gcNew(source, false);
        if (!replacement) return false;
        if (tracks[0] && !ConfigureActors(il, {})) {
            il.gcFree(replacement);
            return false;
        }
        Release(il, tracks[0]);
        tracks[0] = replacement;
        bindingValid = false;
        return true;
    }

    void SelectHifMark(const GakuMotion::jsonlite::Value* marks, int index) {
        layout.Load(marks && index >= 0 ? marks->At(static_cast<size_t>(index)) : nullptr);
        lastActorSample.reset();
    }

    bool ActorSlotReady(size_t slot) const { return actorDirector && slot < tracks.size() && tracks[slot]; }
    bool ActorReady() const { return actorDirector && std::any_of(tracks.begin(), tracks.end(), [](auto* track) { return track != nullptr; }); }
    int EndingCameraCount() const {return ending.count;}
    int EndingCameraIndex() const {return ending.choice;}
    bool SelectEndingCamera(int value) {
        if(value<0 || value>=ending.count) return false;
        ending.choice=value;
        return true;
    }
    bool CameraReady() const { return cameraBound; }
    bool FocusConfirmed() const { return focusConfirmed; }
    bool DirectionalEnabled() const { return directional.Enabled(); }
    const NativeDirectionalLighting& Directional() const { return directional; }
    bool LightShaftEnabled() const { return shaftEnabled; }
    float LightShaftIntensity() const { return shaftIntensity; }
    void TickLighting(UnityIl2CppBridge& il, double seconds, bool equipmentActive) {
        directional.Apply(il, seconds, equipmentActive, casterRecovery);
        ReadLightShaft(il);
    }
    void SetCameraSpotlightsEnabled(UnityIl2CppBridge& il, bool enabled, double seconds) {
        cameraSpotlightsEnabled = enabled && cameraSpotlights.Bound();
        cameraSpotlightTime = seconds;
        if (!cameraSpotlightsEnabled) cameraSpotlights.Apply(il, nullptr);
    }
    void AimCameraSpotlights(UnityIl2CppBridge& il, void* camera) {
        if (!cameraSpotlights.Bound()) return;
        std::array<void*,3> heads{};
        if (camera && cameraSpotlightsEnabled && bindingValid)
            for (const auto& actor : actors) {
                if (!actor.head || !actor.id) continue;
                for (size_t i=0;i<heads.size() && i<bound.size();++i)
                    if (bound[i]==actor.id && !virtualCast.Foreign(i)) heads[i]=il.gcTarget(actor.head);
            }
        nativeHeadMask=0;
        for (auto& a:actorLightAnchors) {
            const size_t i=a.slot;
            if (!heads[i] || !std::isfinite(a.headPositionOffsetY) || !a.target ||
                !(alignedHeadMask&(1u<<i)) || !virtualCast.Ready(il,i) ||
                !a.headConstraint.Native(il,heads[i],a.headPositionOffsetY)) continue;
            // Recheck after the animation pass. A controller alone proves no pose.
            auto* target=il.gcTarget(a.target);
            if (!target) continue;
            const auto actual=il.ReadValue<Vec>(getPosition,target,{NAN,NAN,NAN});
            const auto p=il.ReadValue<Vec>(getPosition,heads[i],{NAN,NAN,NAN});
            if (std::hypot(actual[0]-p[0],actual[1]-p[1]-a.headPositionOffsetY,actual[2]-p[2])<=.0001f)
                nativeHeadMask|=1u<<i;
        }
        cameraSpotlights.Apply(il,camera,heads,cameraSpotlightTime,nativeHeadMask);
    }
    bool VirtualReleasePending() const {return virtualCast.PendingRelease();}
    bool DropRemovedActors(UnityIl2CppBridge& il,std::array<int,nativeActorSlots>& selected) {
        if (!bindingValid || !virtualCast.Enabled()) return false;
        if (!virtualCast.DropRemoved(il,bound,selected,[&](int id){return VirtualActorFor(il,id).controller;}))
            return false;
        probeTicks=0;
        return true;
    }
    std::string VirtualCastStatus() const {return virtualCast.Status();}
    unsigned NativeHeadMask() const {return nativeHeadMask;}
    uint64_t HeadCorrections() const {return headCorrections;}
    uint64_t DirectNativeSkips() const {return cameraSpotlights.DirectNativeSkips();}
    uint64_t DirectManualWrites() const {return cameraSpotlights.DirectManualWrites();}
    bool StartLightingProbe(UnityIl2CppBridge& il, const GakuHostApi& host, int frames, bool nativeCamera,
                            bool watchSpotlights, int lightingScene, std::string_view fixtureMode, int fixture,
                            const std::vector<int>& otherIds) {
        lightingProbeClock = {};
        return lightingProbe.Start(il, host, frames, nativeCamera, watchSpotlights, lightingScene, fixtureMode, fixture,
                                   otherIds, probeCostumeRhapsodySpotlight && !nativeCamera);
    }
    void ExpireFixtureIsolation() { lightingProbe.ExpireFixtureIsolation(); }
    bool LightingProbeRecording() const { return lightingProbe.RecordingStage(); }
    void StopLightingProbe() { lightingProbe.Stop(); }
    void ShutdownLightingProbe() { lightingProbe.Shutdown(); }
    std::string LightingProbeReport(size_t offset, size_t limit) const { return lightingProbe.Report(offset, limit); }
    void TickLightingProbe(UnityIl2CppBridge& il, double stage, double light, double equipment, bool playing) {
        if (lightingProbe.Recording())
            lightingProbeClock = {stage, light, equipment, playing, directional.Expected(), directional.Observe(il), lightingProbe.ReadSpotlights(il), ReadActorProbePose(il)};
    }
    void ReadLightShaft(UnityIl2CppBridge& il) {
        auto* shaft = lightShaft ? il.gcTarget(lightShaft) : nullptr;
        shaftEnabled = shaft && il.ReadBool(getShaftEnabled, shaft);
        shaftIntensity = shaft ? il.ReadValue<float>(getShaftIntensity, shaft, -1.f) : -1.f;
        if (!std::isfinite(shaftIntensity)) shaftIntensity = -1.f;
    }

    void SetCasterRecovery(bool enabled) { casterRecovery = enabled; }
    unsigned CasterRenderers() const { return casterAudit.renderers; }
    unsigned CasterEnabledCount() const { return casterAudit.enabledCasters; }
    uint32_t CasterLayers() const { return casterAudit.layers; }
    std::string MonitorBindingStatus() const { return monitorLinks.Status(); }
    size_t MonitorSourceCount() const { return monitorSources.size(); }
    size_t MonitorPipelineRestored() const {
        size_t count = 0;
        for (const auto& source : monitorSources) count += source.parts.size();
        return count;
    }
    float MonitorFocal() const { return monitorSources.empty() ? 0.f : monitorSources.front().sampledFocal; }
    float MonitorFov() const { return monitorSources.empty() ? 0.f : monitorSources.front().appliedFov; }
    bool MonitorTextureReady() const { return monitorTextureReady; }
    bool VirtualActorEffectAvailable() const { return virtualActorEffectEnabled; }
    bool VirtualActorEffectEnabled() const { return useVirtualActorEffect; }
    const char* VirtualActorEffectStatus() const { return useVirtualActorEffect ? virtualActorEffect.Status() : "disabled"; }
    void SetVirtualActorEffectEnabled(bool enabled) {
        if (useVirtualActorEffect == enabled) return;
        useVirtualActorEffect = enabled;
        virtualActorEffectDirty = true;
    }
    void BindVirtualActorShader(UnityIl2CppBridge& il, const std::vector<void*>& dependencies) {
        if (virtualActorEffectEnabled) virtualActorEffect.BindShader(il, dependencies);
    }

    // DownscalePass draws each actor's AO from capsules, independently of mesh visibility.
    bool HiddenActorAO(UnityIl2CppBridge& il, void* controller) const {
        if (!controller || !ActorsActive() || hiddenActorRenderers.empty()) return false;
        for (const auto& actor : actors) {
            if (!actor.controller || il.gcTarget(actor.controller) != controller) continue;
            if (std::find(bound.begin(), bound.end(), actor.id) != bound.end()) return false;
            return std::any_of(hiddenActorRenderers.begin(), hiddenActorRenderers.end(),
                [&](const auto& entry){ return entry.actor == actor.id && il.gcTarget(entry.handle); });
        }
        return false;
    }

    size_t HiddenActorShadowGroups() const { return hiddenShadowGroups.size(); }
    size_t HiddenCasterLeaks() const { return hiddenCasterLeaks; }
    size_t SleepingActorCount() const { return sleepingActors.size(); }
    size_t HiddenActorRendererCount() const { return hiddenActorRenderers.size(); }

    // A requested actor may still be asleep while bound describes the previous cast.
    // Release its mask before placement and SetCast, without retiring the old cast.
    bool PrepareActorVisibility(UnityIl2CppBridge& il, const std::array<int,nativeActorSlots>& selected) {
        if (sleepingActors.empty() && hiddenActorRenderers.empty() && hiddenShadowGroups.empty()) return true;
        const auto requested = [&](const auto& entry) {
            return std::find(selected.begin(), selected.end(), entry.id) != selected.end();
        };
        if (selected == bound && bindingValid &&
            std::none_of(sleepingActors.begin(), sleepingActors.end(), requested)) return true;
        const auto previous = sleepingActors.size();
        TickActorVisibility(il, true, &selected, true);
        const bool ready = std::none_of(sleepingActors.begin(), sleepingActors.end(), requested);
        if (actorReturnLog.write && previous != sleepingActors.size()) {
            const auto msg = "[GakuStage] pre-bind wake count=" + std::to_string(previous-sleepingActors.size()) +
                " ready=" + std::to_string(ready);
            actorReturnLog.write(actorReturnLog.context,GAKU_LOG_INFO,msg.c_str());
        }
        return ready;
    }

    void TickActorVisibility(UnityIl2CppBridge& il, bool enabled,
                             const std::array<int,nativeActorSlots>* requested = nullptr,
                             bool restoreOnly = false) {
        const bool hideUnbound = enabled && ActorsActive();
        const auto cast = bindingValid ? bound : std::array<int, nativeActorSlots>{};
        const auto isBound = [&](int actor) {
            return std::find(cast.begin(), cast.end(), actor) != cast.end() ||
                (requested && std::find(requested->begin(), requested->end(), actor) != requested->end());
        };
        // Release the previous cast's temporary caster repairs before snapshotting
        // an outgoing actor. Otherwise an authored Off would be saved as On.
        if (hideUnbound && cast != auditCast) casterAudit.Restore(il);
        const auto restore = [&](bool keepUnbound) {
            if (!keepUnbound) hiddenCasterLeaks = 0;
            std::erase_if(sleepingActors, [&](SleepingActor& s) {
                if (keepUnbound && !isBound(s.id) && std::any_of(actors.begin(), actors.end(),
                    [&](const Actor& a) { return a.id==s.id && a.player && il.gcTarget(a.player)==il.gcTarget(s.player); }))
                    return false;
                return s.Release(il);
            });
            std::erase_if(hiddenShadowGroups, [&](const HiddenShadowGroup& entry) {
                auto* group = il.gcTarget(entry.handle);
                if (group && keepUnbound && !isBound(entry.actor) &&
                    std::any_of(actors.begin(), actors.end(), [&](const Actor& a){return a.id == entry.actor;}))
                    return false;
                bool on = true;
                void* args[]{&on};
                if (group) il.InvokeSetter(entry.setter, group, args);
                il.gcFree(entry.handle);
                return true;
            });
            std::erase_if(hiddenActorRenderers, [&](const HiddenActorRenderer& entry) {
                auto* renderer = il.gcTarget(entry.handle);
                if (renderer && keepUnbound && !isBound(entry.actor) &&
                    std::any_of(actors.begin(), actors.end(), [&](const Actor& actor) { return actor.id == entry.actor; }))
                    return false;
                if (renderer) {
                    entry.RestoreShadow(il, renderer);
                    if (entry.disabledByStage) {
                        bool on = true;
                        void* enable[]{&on};
                        il.InvokeSetter(il.mRendererSetEnabled, renderer, enable);
                    }
                    bool original = entry.original;
                    void* args[]{&original};
                    il.InvokeSetter(entry.setter, renderer, args);
                }
                il.gcFree(entry.handle);
                return true;
            });
        };
        restore(hideUnbound);
        if (restoreOnly) {
            nextActorVisibilityScan = 0;
            return;
        }
        if (!hideUnbound) {
            nextActorVisibilityScan = 0;
            return;
        }
        const auto now = GetTickCount64();
        if (cast == visibilityCast && now < nextActorVisibilityScan) return;
        visibilityCast = cast;
        nextActorVisibilityScan = now + 150;
        if (!il.cRenderer) {
            restore(false);
            return;
        }
        // No spare actors means there is nothing to mask. Restore runs above
        // even on a cast change, before skipping the renderer hierarchy query.
        if (hiddenActorRenderers.empty() &&
            std::all_of(actors.begin(), actors.end(), [&](const Actor& a) { return isBound(a.id); })) return;
        auto* component = il.FindClass("UnityEngine", "Component");
        auto* object = il.FindClass("UnityEngine", "GameObject");
        auto* active = object ? il.classGetMethod(object, "get_activeInHierarchy", 0) : nullptr;
        auto* find = il.FindMethodWithParams(component, "GetComponentsInChildren", 2, "System.Type", "Boolean");
        auto* rendererType = il.typeGetObject(il.classGetType(il.cRenderer));
        auto* getForce = il.classGetMethod(il.cRenderer, "get_forceRenderingOff", 0);
        auto* setForce = il.classGetMethod(il.cRenderer, "set_forceRenderingOff", 1);
        const bool hasForce = getForce && setForce;
        auto* getter = hasForce ? getForce : il.mRendererGetEnabled;
        auto* setter = hasForce ? setForce : il.mRendererSetEnabled;
        if (!active || !find || !rendererType || !getter || !setter || !il.mRendererGetEnabled) {
            restore(false);
            return;
        }
        const auto findRenderers = [&](const Actor& actor, bool includeInactive) {
            auto* root = actor.root ? il.gcTarget(actor.root) : nullptr;
            void* args[]{rendererType, &includeInactive};
            return root ? il.Invoke(find, root, args) : nullptr;
        };
        const bool visibleCast = std::any_of(actors.begin(), actors.end(), [&](const Actor& actor) {
            if (!isBound(actor.id)) return false;
            auto* array = findRenderers(actor, false);
            auto* pin = array ? il.gcNew(array, true) : nullptr;
            if (!pin) return false;
            auto** items = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
            bool visible = false;
            for (uintptr_t i = 0, count = il.arrayLength(array); i < count && !visible; ++i) {
                auto* renderer = items[i];
                if (!renderer || !il.ReadBool(il.mRendererGetEnabled, renderer) ||
                    (getForce && il.ReadBool(getForce, renderer))) continue;
                auto* owner = il.Invoke(il.mComponentGetGo, renderer);
                visible = owner && il.ReadBool(active, owner);
            }
            il.gcFree(pin);
            return visible;
        });
        if (!visibleCast) {
            restore(false);
            return;
        }
        auto* getShadow = il.classGetMethod(il.cRenderer, "get_shadowCastingMode", 0);
        auto* setShadow = il.classGetMethod(il.cRenderer, "set_shadowCastingMode", 1);
        hiddenCasterLeaks = 0;
        auto* groupClass = il.FindClass("VL", "VLActorShadowGroup");
        auto* behaviour = groupClass ? il.FindClass("UnityEngine", "Behaviour") : nullptr;
        auto* groupType = groupClass ? il.typeGetObject(il.classGetType(groupClass)) : nullptr;
        auto* groupGet = behaviour ? il.classGetMethod(behaviour, "get_enabled", 0) : nullptr;
        auto* groupSet = behaviour ? il.classGetMethod(behaviour, "set_enabled", 1) : nullptr;
        bool off = false;
        void* disable[]{&off};
        for (auto& entry : hiddenShadowGroups) {
            auto* group = il.gcTarget(entry.handle);
            if (group && groupGet && il.ReadBool(groupGet, group))
                il.InvokeSetter(entry.setter, group, disable);
        }
        const auto suppress = [&](HiddenActorRenderer& entry, void* renderer) {
            entry.SuppressShadow(il, renderer);
            entry.DisableRenderer(il, renderer);
            if (il.ReadBool(il.mRendererGetEnabled, renderer) ||
                (getShadow && il.ReadValue<int>(getShadow, renderer, -1) > 0)) ++hiddenCasterLeaks;
        };
        for (auto& entry : hiddenActorRenderers) {
            if (auto* renderer = il.gcTarget(entry.handle)) {
                suppress(entry, renderer);
                bool hidden = !entry.original;
                void* args[]{&hidden};
                il.InvokeSetter(entry.setter, renderer, args);
            }
        }
        for (const auto& actor : actors) {
            if (isBound(actor.id)) continue;
            if (groupType && groupGet && groupSet && actor.root) {
                bool inactive = true;
                void* args[]{groupType, &inactive};
                auto* root = il.gcTarget(actor.root);
                auto* groups = root ? il.Invoke(find, root, args) : nullptr;
                if (auto* pin = groups ? il.gcNew(groups, true) : nullptr) {
                    auto** list = reinterpret_cast<void**>(static_cast<char*>(groups)+32);
                    for (uintptr_t i=0; i<il.arrayLength(groups); ++i) {
                        auto* group = list[i];
                        if (!group || !il.ReadBool(groupGet, group) ||
                            std::any_of(hiddenShadowGroups.begin(), hiddenShadowGroups.end(),
                                [&](const auto& e){return il.gcTarget(e.handle)==group;})) continue;
                        if (auto* handle = il.gcNew(group,false)) {
                            if (il.InvokeSetter(groupSet,group,disable))
                                hiddenShadowGroups.push_back({actor.id,handle,groupSet});
                            else il.gcFree(handle);
                        }
                    }
                    il.gcFree(pin);
                }
            }
            auto* array = findRenderers(actor, true);
            auto* pin = array ? il.gcNew(array, true) : nullptr;
            if (!pin) continue;
            auto** renderers = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
            for (uintptr_t i = 0, length = il.arrayLength(array); i < length; ++i) {
                auto* renderer = renderers[i];
                if (!renderer || il.ReadValue<bool>(getter, renderer, hasForce) == hasForce) continue;
                auto* handle = il.gcNew(renderer, false);
                if (!handle) continue;
                bool hidden = hasForce;
                void* args[]{&hidden};
                if (il.InvokeSetter(setter, renderer, args) &&
                    il.ReadValue<bool>(getter, renderer, !hidden) == hidden) {
                    auto& entry = hiddenActorRenderers.emplace_back(HiddenActorRenderer{
                        actor.id, handle, setter, !hidden, getShadow, setShadow});
                    suppress(entry, renderer);
                } else il.gcFree(handle);
            }
            il.gcFree(pin);
            if (!actor.player || std::any_of(sleepingActors.begin(), sleepingActors.end(),
                [&](const auto& s){return s.id==actor.id;}) ||
                !std::any_of(hiddenActorRenderers.begin(),hiddenActorRenderers.end(),
                    [&](const auto& r){return r.actor==actor.id;})) continue;
            auto* player = il.gcTarget(actor.player);
            if (!player || std::any_of(actors.begin(),actors.end(),[&](const Actor& other){
                return other.id!=actor.id && other.player && il.gcTarget(other.player)==player;
            })) continue;
            SleepingActor clock;
            if (clock.Capture(il,actor.id,player)) sleepingActors.push_back(clock);
        }
    }

    void TickStageRenderers(UnityIl2CppBridge& il, bool photography) {
        if (virtualActorEffectDirty) UpdateVirtualActorEffect(il);
        auto* monitor = monitorCamera ? il.gcTarget(monitorCamera) : nullptr;
        auto* texture = monitor ? il.Invoke(monitorGetTexture, monitor) : nullptr;
        monitorTextureReady = photography && texture && il.ReadBool(monitorTextureCreated, texture);
        if (monitorTextureReady && !monitorSources.empty()) {
            // The photo graph computes constraints before Stage's manual actor sample.
            // Refresh only supported attachment chains before updating the monitor state.
            monitorLinks.Sync(il,[&](size_t slot)->Vec {
                if (virtualCast.Foreign(slot)) return {NAN,NAN,NAN};
                if (bindingValid && bound[slot]) for (const auto& a:actors)
                    if (a.id==bound[slot] && a.head) return FocusPosition(il,a.head);
                return {NAN,NAN,NAN};
            });
            Vec up{0.f, 1.f, 0.f};
            float delta = -1.f;
            void* args[]{&up, &delta};
            for (auto& lease : monitorSources)
                if (auto* source = il.gcTarget(lease.camera)) {
                    SyncMonitorLens(il, lease, source, false);
                    il.InvokeSetter(lease.update, source, args);
                }
        }
        const std::array<int, nativeActorSlots> current = photography && bindingValid ? bound : std::array<int, nativeActorSlots>{};
        if (current == auditCast && casterRecovery == auditRecovery && GetTickCount64() < nextCasterProbe) return;
        nextCasterProbe = GetTickCount64() + 1000;
        auditCast = current;
        auditRecovery = casterRecovery;
        std::vector<void*> owners;
        for (const auto id : current) {
            if (!id) continue;
            const auto match = std::find_if(actors.begin(), actors.end(), [&](const Actor& a) { return a.id == id; });
            auto* root = match != actors.end() && match->root ? il.gcTarget(match->root) : nullptr;
            if (auto* owner = root ? il.Invoke(il.mComponentGetGo, root) : nullptr) owners.push_back(owner);
        }
        casterAudit.Sample(il, owners, casterRecovery);
    }

    void TickTitanOverlay(UnityIl2CppBridge& il, bool enabled) {
        titanOverlay.Apply(il, enabled ? RenderCamera(il) : nullptr);
    }
    void TickSubtitleOverlay(UnityIl2CppBridge& il, int ownerScene, bool enabled,
                             const std::string& subtitle, const std::string& chinese,
                             const SubtitleLineStyle& originalStyle, const SubtitleLineStyle& chineseStyle,
                             const std::filesystem::path& fontPath) {
        const auto fontFor = [&](const SubtitleLineStyle& style) {
            if (style.font.empty() || style.font == "native") return fontPath;
            wchar_t windows[MAX_PATH]{};
            const auto length = GetWindowsDirectoryW(windows, MAX_PATH);
            if (!length || length >= MAX_PATH) return fontPath;
            return std::filesystem::path(windows) / L"Fonts" / style.font;
        };
        void* controls = enabled ? PhotographyControlsGroup(il, ownerScene) : nullptr;
        stageSubtitle.Update(il, controls, enabled, subtitle, fontFor(originalStyle), fontPath, originalStyle);
        stageSubtitleChinese.Update(il, controls, enabled, chinese, fontFor(chineseStyle), fontPath, chineseStyle);
    }
    bool StageSubtitleActive() const { return stageSubtitle.Active(); }
    const char* StageSubtitleStatus() const { return stageSubtitle.Status(); }
    bool TitanOverlayActive() const { return titanOverlay.Active(); }

    bool BackgroundCameraBound() const { return backgroundCanvas.Active(); }
    float BackgroundPlaneDistance() const { return backgroundCanvas.PlaneDistance(); }
    const auto& BackgroundViewport() const { return backgroundCanvas.Viewport(); }

    const char* BackgroundStatus() const { return backgroundCanvas.Status(); }

    const NativeBackgroundMovies& BackgroundMovies() const { return backgroundCanvas.Movies(); }
    NativeBackgroundMovies::Preparation PrepareBackgroundMovies(UnityIl2CppBridge& il) {
        return backgroundCanvas.PrepareMovies(il);
    }
    void TickBackground(UnityIl2CppBridge& il, bool followCamera, double seconds, bool playing, bool seeking) {
        moviePending=cutClock && followCamera && playing && !seeking && backgroundCanvas.Movies().Enabled();
        if (moviePending) {
            backgroundEnabled=true;
            backgroundTime=seconds;
            if (outputSample.pending) backgroundCanvas.PrimeLayout(il,outputSample.request);
            return;
        }
        backgroundCanvas.AdvanceMovies(il, followCamera, playing, seeking, seconds);
        backgroundEnabled = followCamera;
        backgroundTime = seconds;
        backgroundCanvas.Apply(il, followCamera ? RenderCamera(il) : nullptr, seconds);
    }

    void* PhotoTarget(UnityIl2CppBridge& il) const {
        if (!il.ready) return nullptr;
        if (stageOutput.Visible()) return stageOutput.PresentationTexture(il);
        auto* camera=RenderCamera(il);
        auto* klass=il.FindClass("UnityEngine","Camera");
        return camera && klass ? il.Invoke(il.classGetMethod(klass,"get_targetTexture",0),camera) : nullptr;
    }
    void* RenderCamera(UnityIl2CppBridge& il) const {
        return stageOutput.Visible() ? stageOutput.Output(il) : il.Invoke(il.mCameraMain, nullptr);
    }

    void ReleaseFocusBeforeTimeline(UnityIl2CppBridge& il) { focusVolume.Restore(il); }
    bool VolumeFocusConfirmed() const { return volumeFocusConfirmed; }
    float SampledFocusDistance() const { return sampledFocusDistance; }
    float SignedFocusDepth() const { return cameraShot < 0 ? NAN : signedFocusDepth; }
    const char* FocusBinding() const { return focusBinding; }
    int FocusActorSlot() const { return focusActorSlot; }
    void SetDepthDeduplication(bool enabled) { deduplicateDepth = enabled; }
    void SetBokehBudget(bool enabled) { budgetBokeh = enabled; }
    std::string DepthPerformance() const {
        return R"({"deduplicated":)" + std::string(deduplicateDepth ? "true" : "false") +
            R"(,"bokehBudget":)" + (budgetBokeh ? "true" : "false") +
            R"(,"bokehApplied":)" + (lightingProbe.BokehBudgetApplied() ? "true" : "false") +
            R"(,"updates":)" + std::to_string(depthUpdates) +
            R"(,"updateNs":)" + std::to_string(depthUpdateNs) +
            R"(,"hookCalls":)" + std::to_string(lightingProbe.DepthHookCalls()) +
            R"(,"hookNs":)" + std::to_string(lightingProbe.DepthHookNanoseconds()) + "}";
    }
    const char* RenderDepthStatus() const { return lightingProbe.StageDepthStatus(); }
    size_t ControllerFocusVolumeCount() const { return focusVolume.ControllerVolumeCount(); }
    uint32_t SampledDepthVolumeMask() const { return sampledDepthVolumeMask; }
    const char* FocusStatus() const { return focusStatus; }
    size_t FocusTargetCount() const {
        return std::count_if(shots.begin(), shots.end(), [](const Shot& shot) { return shot.focusTarget != nullptr; });
    }
    bool StageShadowsConfirmed() const { return stageShadowsConfirmed; }
    int ActorShadowRendererFeature() const { return actorShadowRendererFeature; }
    int PhotographyVolumeMask() const { return photographyVolumeMask; }
    int ActorShadowPassSupports() const { return actorShadowPassSupports; }
    int ActorShadowMapAllocated() const { return actorShadowMapAllocated; }
    int64_t ActorShadowFilterMask() const { return actorShadowFilterMask; }
    float ActorShadowPassStrength() const { return actorShadowPassStrength; }

    void InspectShadowRenderer(UnityIl2CppBridge& il, void* cameraData) {
        auto* cameraClass = il.FindClass("UnityEngine.Rendering.Universal", "UniversalAdditionalCameraData");
        auto* rendererClass = il.FindClass("UnityEngine.Rendering.Universal", "ScriptableRenderer");
        auto* featureClass = il.FindClass("VL.Rendering", "DrawActorShadowPass");
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        if (!cameraClass || !cameraData) return;
        photographyVolumeMask = il.ReadValue<int>(il.classGetMethod(cameraClass, "get_volumeLayerMask", 0), cameraData, -1);
        if (!rendererClass || !featureClass || !module) return;
        const auto objectClass = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_object_get_class"));
        auto* renderer = il.Invoke(il.classGetMethod(cameraClass, "get_scriptableRenderer", 0), cameraData);
        auto* features = renderer ? il.Invoke(il.classGetMethod(rendererClass, "get_rendererFeatures", 0), renderer) : nullptr;
        if (!features || !objectClass) return;
        auto* list = objectClass(features);
        auto* getCount = il.classGetMethod(list, "get_Count", 0);
        auto* getItem = il.classGetMethod(list, "get_Item", 1);
        if (!getCount || !getItem) return;
        const int count = il.ReadValue<int>(getCount, features, -1);
        if (count < 0 || count > 128) return;
        actorShadowRendererFeature = 0;
        const auto field = reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(module, "il2cpp_class_get_field_from_name"));
        const auto fieldType = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_field_get_type"));
        const auto typeCode = reinterpret_cast<int(*)(void*)>(GetProcAddress(module, "il2cpp_type_get_type"));
        const auto classFromType = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_class_from_type"));
        const auto typedField = [&](void* klass, const char* name, int type) -> void* {
            auto* member = field && klass ? field(klass, name) : nullptr;
            auto* actual = member && fieldType ? fieldType(member) : nullptr;
            return actual && typeCode && typeCode(actual) == type ? member : nullptr;
        };
        auto* passClass = il.FindClass("VL.Rendering", "ActorShadowPass");
        actorShadowPassField = typedField(featureClass, "_pass", 0x12);
        actorShadowSupportsField = typedField(passClass, "_supportsShadow", 0x02);
        actorShadowMapField = typedField(passClass, "_actorShadowmapTexture", 0x12);
        actorShadowDataField = typedField(passClass, "_actorShadowData", 0x11);
        auto* dataClass = actorShadowDataField && classFromType ? classFromType(fieldType(actorShadowDataField)) : nullptr;
        actorShadowStrengthField = typedField(dataClass, "strength", 0x0c);
        auto* filterClass = il.FindClass("UnityEngine.Rendering", "FilteringSettings");
        actorShadowFilterField = typedField(passClass, "_filteringSettings", 0x11);
        if (actorShadowFilterField && (!classFromType || classFromType(fieldType(actorShadowFilterField)) != filterClass))
            actorShadowFilterField = nullptr;
        shadowFilterMaskField = typedField(filterClass, "m_LayerMask", 0x08);
        for (int index = 0; index < count; ++index) {
            void* args[]{&index};
            auto* feature = il.Invoke(getItem, features, args);
            if (!feature || objectClass(feature) != featureClass) continue;
            actorShadowRendererFeature = 1;
            if (actorShadowPassField && actorShadowSupportsField)
                shadowFeatureHandle = il.gcNew(feature, false);
            break;
        }
    }

    void ReleaseStageShadows(UnityIl2CppBridge& il) {
        if (shadowCameraHandle) {
            void* args[]{&originalRenderShadows};
            il.InvokeSetter(setRenderShadows, il.gcTarget(shadowCameraHandle), args);
            Release(il, shadowCameraHandle);
        }
        Release(il, shadowOwnerHandle);
        Release(il, shadowFeatureHandle);
        actorShadowPassSupports = -1;
        actorShadowMapAllocated = -1;
        actorShadowFilterMask = -1;
        actorShadowPassStrength = -1.f;
        nextShadowPassProbe = 0;
        shadowTransitions=0;
        stageShadowsConfirmed = false;
        actorShadowRendererFeature = -1;
        photographyVolumeMask = -1;
    }

    void TickStageShadows(UnityIl2CppBridge& il, bool photography) {
        auto* camera = photography && nativeRenderShadows && getRenderShadows && setRenderShadows ?
            RenderCamera(il) : nullptr;
        if (shadowOwnerHandle && il.gcTarget(shadowOwnerHandle) != camera) ReleaseStageShadows(il);
        if (!camera) return;
        if (!shadowOwnerHandle) {
            auto* owner = il.Invoke(il.mComponentGetGo, camera);
            if (!owner) return;
            shadowOwnerHandle = il.gcNew(camera, false);
            if (!shadowOwnerHandle) return;
            Visit(il, il.FindClass("UnityEngine.Rendering.Universal", "UniversalAdditionalCameraData"),
                il.ReadSceneHandle(owner), [&](void* component, void* go) {
                    if (owner != go || shadowCameraHandle) return;
                    originalRenderShadows = il.ReadBool(getRenderShadows, component);
                    shadowCameraHandle = il.gcNew(component, false);
                    InspectShadowRenderer(il, component);
                });
        }
        if (!shadowCameraHandle) return;
        auto* data = il.gcTarget(shadowCameraHandle);
        bool enabled = true;
        void* args[]{&enabled};
        stageShadowsConfirmed = il.ReadBool(getRenderShadows, data) ||
            (il.InvokeSetter(setRenderShadows, data, args) && il.ReadBool(getRenderShadows, data));
        if (shadowFeatureHandle && readField && GetTickCount64() >= nextShadowPassProbe) {
            const int previousSupport=actorShadowPassSupports;
            nextShadowPassProbe = GetTickCount64() + 250;
            auto* feature = il.gcTarget(shadowFeatureHandle);
            void* pass = nullptr;
            if (feature) readField(feature, actorShadowPassField, &pass);
            actorShadowPassSupports = -1;
            actorShadowMapAllocated = -1;
            actorShadowPassStrength = -1.f;
            if (pass) {
                bool supports = false;
                readField(pass, actorShadowSupportsField, &supports);
                actorShadowPassSupports = supports ? 1 : 0;
                if (actorShadowMapField) {
                    void* shadowMap = nullptr;
                    readField(pass, actorShadowMapField, &shadowMap);
                    actorShadowMapAllocated = shadowMap ? 1 : 0;
                }
                if (actorShadowFilterField && shadowFilterMaskField && boxField) {
                    auto* filter = boxField(actorShadowFilterField, pass);
                    if (filter) {
                        uint32_t bits = 0;
                        readField(filter, shadowFilterMaskField, &bits);
                        actorShadowFilterMask = bits;
                    }
                }
                if (actorShadowStrengthField && boxField) {
                    auto* data = boxField(actorShadowDataField, pass);
                    float strength = NAN;
                    if (data) readField(data, actorShadowStrengthField, &strength);
                    if (std::isfinite(strength)) actorShadowPassStrength = strength;
                }
                if (engineLive && bindingValid && previousSupport>=0 &&
                    previousSupport!=actorShadowPassSupports && shadowTransitions<32 && std::any_of(bound.begin(),bound.end(),[](int id){return id!=0;})) {
                    ++shadowTransitions;
                    for (size_t i=0;i<bound.size();++i) if (bound[i])
                        TracePlacement(il,"shadow-probe",proportionTime,i,"readback");
                }
            }
        }
    }
    bool PlacementReady() const { return getPosition && getRotation && setPose && objectAlive && eulerMethod; }
    bool HasLayout(size_t slot) const {
        return PlacementReady() && (layout.Has(slot) ||
            (engineLive && slot < engineLayoutSlots.size() && engineLayoutSlots[slot]));
    }
    bool ActorHasRoot(int id) const {
        return PlacementReady() && std::any_of(actors.begin(), actors.end(), [&](const Actor& actor) {
            return actor.id == id && actor.root;
        });
    }
    bool CameraActive() const { return cameraHandle && cameraRenderWrites > 0; }
    const char* PresetCameraPoseSource() const {
        if (!CameraActive()) return "idle";
        if (authoredCameraSample) return "authored_cut";
        return nativeCameraSample ? "cinemachine" : "shot_transform";
    }
    bool NativeCameraActive() const { return CameraActive() && nativeCameraSample; }
    bool StageCameraOutput() const { return stageOutput.Visible(); }
    const std::string& TaaStatus() const { return stageOutput.TaaStatus(); }
    size_t ActorOcclusionOverrideCount() const { return actorOcclusionOverrides.size(); }
    unsigned ActorOcclusionRestoreFailures() const { return actorOcclusionRestoreFailures; }

    std::optional<bool> ReadActorOcclusion(UnityIl2CppBridge& il, void* renderer, void* getter) {
        if (getter) {
            auto* boxed = il.Invoke(getter, renderer);
            auto* value = boxed && il.objectUnbox ? il.objectUnbox(boxed) : nullptr;
            if (value) return *static_cast<bool*>(value);
        }
        if (!readNativeDynamicOcclusion) {
            auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
            if (!assembly) return std::nullopt;
            auto resolve = reinterpret_cast<void*(*)(const char*)>(GetProcAddress(assembly, "il2cpp_resolve_icall"));
            auto field = reinterpret_cast<void*(*)(void*, const char*)>(
                GetProcAddress(assembly, "il2cpp_class_get_field_from_name"));
            readRendererField = reinterpret_cast<decltype(readRendererField)>(
                GetProcAddress(assembly, "il2cpp_field_get_value"));
            auto* object = il.FindClass("UnityEngine", "Object");
            rendererCachedPointerField = object && field ? field(object, "m_CachedPtr") : nullptr;
            if (!resolve || !rendererCachedPointerField || !readRendererField) return std::nullopt;
            readNativeDynamicOcclusion = reinterpret_cast<decltype(readNativeDynamicOcclusion)>(
                resolve("UnityEngine.Renderer::get_allowOcclusionWhenDynamic_Injected(System.IntPtr)"));
        }
        void* nativeRenderer{};
        if (readNativeDynamicOcclusion) readRendererField(renderer, rendererCachedPointerField, &nativeRenderer);
        if (!nativeRenderer) return std::nullopt;
        return readNativeDynamicOcclusion(nativeRenderer);
    }

    void RestoreActorOcclusion(UnityIl2CppBridge& il) {
        bool enabled = true;
        void* args[]{&enabled};
        auto* getter = il.cRenderer ? il.classGetMethod(il.cRenderer, "get_allowOcclusionWhenDynamic", 0) : nullptr;
        for (auto* handle : actorOcclusionOverrides) {
            if (auto* renderer = il.gcTarget(handle); renderer && ReadActorOcclusion(il, renderer, getter).has_value()) {
                if (!il.InvokeSetter(actorOcclusionSetter, renderer, args) ||
                    ReadActorOcclusion(il, renderer, getter) != std::optional<bool>{true})
                    ++actorOcclusionRestoreFailures;
            }
            il.gcFree(handle);
        }
        actorOcclusionOverrides.clear();
        actorOcclusionCast = {};
        nextActorOcclusionScan = 0;
        actorOcclusionSetter = nullptr;
    }

    bool ProtectActorsFromOcclusion(UnityIl2CppBridge& il) {
        if (!bindingValid || !il.cRenderer) return false;
        if (actorOcclusionCast != bound) RestoreActorOcclusion(il);
        const auto now = GetTickCount64();
        if (now < nextActorOcclusionScan) return true;
        auto* component = il.FindClass("UnityEngine", "Component");
        auto* find = component ? il.FindMethodWithParams(component, "GetComponentsInChildren", 2,
            "System.Type", "Boolean") : nullptr;
        auto* type = il.typeGetObject(il.classGetType(il.cRenderer));
        auto* getter = il.classGetMethod(il.cRenderer, "get_allowOcclusionWhenDynamic", 0);
        auto* setter = il.classGetMethod(il.cRenderer, "set_allowOcclusionWhenDynamic", 1);
        if (!find || !type || !setter) return false;
        actorOcclusionSetter = setter;
        bool includeInactive = true, disabled = false;
        void* findArgs[]{type, &includeInactive};
        void* disableArgs[]{&disabled};
        bool found = false;
        for (int id : bound) {
            if (!id) continue;
            const auto actor = std::find_if(actors.begin(), actors.end(), [id](const Actor& item) { return item.id == id; });
            auto* root = actor != actors.end() && actor->root ? il.gcTarget(actor->root) : nullptr;
            auto* array = root ? il.Invoke(find, root, findArgs) : nullptr;
            auto* pin = array ? il.gcNew(array, true) : nullptr;
            if (!pin) return false;
            const auto length = il.arrayLength(array);
            auto** renderers = reinterpret_cast<void**>(static_cast<char*>(il.gcTarget(pin)) + 32);
            bool protectedActor = false;
            for (uintptr_t i = 0; i < length; ++i) {
                auto* renderer = renderers[i];
                if (!renderer) continue;
                protectedActor = true;
                const auto original = ReadActorOcclusion(il, renderer, getter);
                if (!original.has_value()) {
                    il.gcFree(pin);
                    return false;
                }
                if (!*original) continue;
                const bool tracked = std::any_of(actorOcclusionOverrides.begin(), actorOcclusionOverrides.end(),
                    [&](void* handle) { return il.gcTarget(handle) == renderer; });
                auto* handle = tracked ? nullptr : il.gcNew(renderer, false);
                if (handle) actorOcclusionOverrides.push_back(handle);
                if ((!tracked && !handle) || !il.InvokeSetter(setter, renderer, disableArgs) ||
                    ReadActorOcclusion(il, renderer, getter) != std::optional<bool>{false}) {
                    il.gcFree(pin);
                    return false;
                }
            }
            il.gcFree(pin);
            if (!protectedActor) return false;
            found = true;
        }
        if (!found) return false;
        actorOcclusionCast = bound;
        nextActorOcclusionScan = now + 250;
        return true;
    }

    bool ApplyNativeOcclusionTest(UnityIl2CppBridge& il, bool requested, bool protectActors) {
        if (requested && stageOutput.Visible() && (!protectActors || ProtectActorsFromOcclusion(il)) &&
            stageOutput.ApplyNativeOcclusionTest(il, true)) return true;
        stageOutput.ApplyNativeOcclusionTest(il, false);
        if (actorOcclusionSetter) RestoreActorOcclusion(il);
        return false;
    }
    uint64_t CameraRenderWrites() const { return cameraRenderWrites; }
    uint64_t CameraPoseSamples() const { return cameraPoseSamples; }
    uint64_t StageRenderFrames() const { return stageRenderFrames.load(std::memory_order_relaxed); }
    double OutputPoseTime() const { return cameraPoseSampleTime; }
    bool CanCountStageRenderFrames() const { return faceProbeFrame != nullptr; }
    ULONGLONG CameraBeginMs() const { return cameraBeginMs; }
    ULONGLONG CameraEndMs() const { return cameraEndMs; }
    bool CameraRecoveryPending() const { return cameraWatchdog.grace; }
    int CameraShot() const { return cameraShot; }
    const char* PresetLensSource() const { return presetLensSource; }
    bool LetterboxActive() const { return presentationFit.Active() || letterbox.Active(); }
    const char* LetterboxStatus() const {
        if (letterbox.Active()) return "photography_overlay_visible";
        return textureLetterbox ? presentationFit.Status() : letterbox.Status();
    }
    const char* LetterboxParent() const {
        if (letterbox.Active() && photoOverlayRoot) return "before_photography_controls";
        return textureLetterbox || nativeFilmGate ? letterboxParent : "unbound";
    }
    unsigned LetterboxNativeSurfaces() const { return textureLetterbox ? letterboxNativeSurfaces : 0; }
    bool NativeFilmGate() const { return nativeFilmGate; }
    float PresetFocalLength() const { return cameraHandle ? sampledFocalLength : 0.f; }
    float PresetDisplayAspect() const { return presetProjectionActive ? presetDisplayAspect : 0.f; }
    float PresetNativeWideAspect() const { return liveLensAspect; }
    float PresetVerticalMagnification() const { return presetProjectionActive ? presetProjection[5] : 0.f; }
    float PresetHorizontalMagnification() const { return presetProjectionActive ? presetProjection[0] : 0.f; }
    const char* CameraFailure() const { return cameraFailure; }
    bool ArmSwingProbe(int actor,double from,double to,int frames) {
        return bindingValid && actor && std::find(bound.begin(),bound.end(),actor)!=bound.end() &&
            swingProbe.Arm(actor,from,to,frames);
    }
    bool ArmFirstEvaluation(int actor) {
        return ActorReady() && HasActor(actor) && firstEvaluation.Arm(actor);
    }
    std::string FirstEvaluationReport() const { return firstEvaluation.Report(); }
    uint32_t PhotographyGraphsRestored() const { return photographyPlayback.restored; }
    uint32_t PhotographyGraphsUnavailable() const { return photographyPlayback.unavailable; }
    uint32_t PhotographyControllersRestored() const { return photographyPlayback.controllerRestored; }
    uint32_t PhotographyControllersUnavailable() const { return photographyPlayback.controllerUnavailable; }
    const char* SwingOriginStatus() const { return swingOriginStatus; }
    bool EngineLive() const { return engineLive; }
    bool AtStageStart(UnityIl2CppBridge& il,double actorTarget,double cameraTarget) const {
        const auto parked=[&](const EngineLiveTransport& graph,void* handle,double target) {
            if (!graph.started) return true;
            auto* director=handle?il.gcTarget(handle):nullptr;
            return director && !graph.running && graph.time &&
                StageStartGate::Matches(il.ReadValue<double>(graph.time,director,-1.),target);
        };
        return (!bindingValid || parked(engineTransport,actorDirector,actorTarget)) &&
               (!cameraHandle || ending.count || parked(engineCamera,cameraDirector,cameraTarget));
    }
    // Run once during mount, before transport starts. No Play, Evaluate, Render or
    // material mutation: the native graph retains ownership of the first frame.
    void WarmLive(UnityIl2CppBridge& il, int scene, const GakuMotion::jsonlite::Value& profile,
                  GakuLogService* log) {
        if (!scene || !profile.Find("warmup")) return;
        LiveWarmup plan;
        const auto count=ending.count ? size_t(ending.count) : shots.size();
        if (!plan.Read(profile,count)) {
            if (log && log->write) log->write(log->context,GAKU_LOG_WARNING,"[GakuStage] Ignored incompatible Live warmup plan.");
            return;
        }
        const auto start=std::chrono::steady_clock::now();
        const auto touchTransform=[&](void* transform) {
            if (transform && il.Invoke(getPosition,transform) && il.Invoke(getRotation,transform))
                ++plan.cameras;
        };
        if (ending.count) {
            for (int i=0;i<ending.count;++i) {
                auto* handle=ending.entries[i].camera;
                auto* camera=handle ? il.gcTarget(handle) : nullptr;
                auto* go=camera ? il.Invoke(il.mComponentGetGo,camera) : nullptr;
                if (go) touchTransform(il.Invoke(getTransform,go));
            }
        } else {
            for (const auto& shot : shots)
                if (shot.transform) touchTransform(il.gcTarget(shot.transform));
        }
        auto* particles=il.FindClass("UnityEngine","ParticleSystemRenderer");
        auto* mat=il.FindClass("UnityEngine","Material");
        auto* tex=il.FindClass("UnityEngine","Texture");
        auto* shared=il.cRenderer ? il.classGetMethod(il.cRenderer,"get_sharedMaterials",0) : nullptr;
        auto* has=mat ? il.FindMethodWithParams(mat,"HasProperty",1,"String") : nullptr;
        auto* get=mat ? il.FindMethodWithParams(mat,"GetTexture",1,"String") : nullptr;
        auto* passes=mat ? il.classGetMethod(mat,"get_passCount",0) : nullptr;
        auto* native=tex ? il.classGetMethod(tex,"GetNativeTexturePtr",0) : nullptr;
        if (!plan.materials.empty() && particles && shared && has && get && native && il.stringNew) {
            Visit(il,particles,scene,[&](void* renderer,void*) {
                auto* array=il.Invoke(shared,renderer);
                auto* pin=array ? il.gcNew(array,true) : nullptr;
                if (!pin) return;
                auto** items=reinterpret_cast<void**>(static_cast<char*>(array)+32);
                for (uintptr_t i=0,n=il.arrayLength(array);i<n;++i) {
                    plan.Material(items[i],[&](void* m){return Name(il,m);},
                        [&](void* m){return il.ReadValue<int>(passes,m);},
                        [&](void* m,const char* key)->void* {
                            void* args[]{il.stringNew(key)};
                            return args[0] && il.ReadValue<bool>(has,m,false,args) ? il.Invoke(get,m,args) : nullptr;
                        },
                        [&](void* t){return il.ReadValue<uintptr_t>(native,t)!=0;});
                }
                il.gcFree(pin);
            },true);
        }
        if (log && log->write) {
            const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            const auto msg="[GakuStage] Live warmup "+profile.StringPath("timeline","")+" cameras="+std::to_string(plan.cameras)+"/"+
                std::to_string(count)+" materials="+std::to_string(plan.matched)+"/"+
                std::to_string(plan.materials.size())+" passesReady="+std::to_string(plan.passes)+
                " textureHandles="+std::to_string(plan.resident)+"/"+std::to_string(plan.textures.size())+
                " elapsedMs="+std::to_string(ms);
            log->write(log->context,plan.cameras==count && (plan.materials.empty() || plan.resident) ? GAKU_LOG_INFO : GAKU_LOG_WARNING,msg.c_str());
        }
    }

    void BeginPlacementLog(const std::string& stage) {
        cutTrace={};
        cutTrace.enabled=stage=="env_3d_live_hmsz006-00-noon";
        placementTag="[GakuStage] placement load="+std::to_string(GetTickCount64())+" stage="+stage;
        nextPlacementLog=-1; lateSamples=0; traceRender=false;
        postAnchorSamples=0;
        if (actorReturnLog.write) actorReturnLog.write(actorReturnLog.context,GAKU_LOG_INFO,
            (placementTag+" phase=bind engine="+std::to_string(engineLive)+" valid="+std::to_string(bindingValid)).c_str());
    }
    void SetActorReturnLog(GakuLogService* log) { actorReturnLog=log?*log:GakuLogService{}; }
    void ReportWindRoute(GakuLogService* log,double seconds) {
        if (!log || !log->write || !engineLive || !engineWindSources) return;
        const auto& w=liveWind;
        const unsigned route=w.nativeApplied | (w.linked<<3) | (w.managers<<5) |
            (unsigned(w.activeCount>0)<<7) | (unsigned(w.frameValid)<<8) | (unsigned(w.nativeRejected!=0)<<9) |
            (w.borrowedMask<<10) | (w.missingRigMask<<13) | (w.missingManagerMask<<16);
        if (lastWindRoute==route && lastWindCast==bound && lastWindSources==w.activeSources) return;
        lastWindSources=w.activeSources;
        lastWindRoute=route;
        lastWindCast=bound;
        auto message=std::string("[GakuStage] Live wind t=")+std::to_string(seconds)+" slots="+std::to_string(bound[0])+","+
            std::to_string(bound[1])+","+std::to_string(bound[2])+" "+w.Status(engineWindSources);
        log->write(log->context,w.nativeSetter && !w.nativeRejected ? GAKU_LOG_INFO : GAKU_LOG_WARNING,message.c_str());
    }
    void SetPlayerClock(bool enabled){usePlayerClock=enabled;lastActorSample.reset();}
    std::string ActorRuntimeReport() const {
        return std::string(R"({"held":)")+std::to_string(heldSamples)+R"(,"samples":)"+std::to_string(poseSamples)+
            R"(,"physicsNs":)"+std::to_string(photographyPlayback.physicsNs)+
            R"(,"physicsSamples":)"+std::to_string(photographyPlayback.physicsSamples)+
            R"(,"sampleNs":)"+std::to_string(sampleNs)+
            R"(,"wind":)"+liveWind.Status(engineWindSources)+
            R"(,"shotPhysics":)"+liveWind.ShotPhysicsStatus()+
            R"(,"heldGraphs":)"+std::to_string(photographyPlayback.HeldGraphs())+
            R"(,"driver":)"+(engineLive ? "\"native\"" : "\"stage\"")+
            R"(,"enginePlaying":)"+(engineTransport.running ? "true" : "false")+
            R"(,"engineTime":)"+std::to_string(std::isfinite(engineTransport.observed) ? engineTransport.observed : -1.)+
            R"(,"engineCorrections":)"+std::to_string(engineTransport.corrections)+
            R"(,"engineWindSources":)"+std::to_string(engineWindSources)+
            R"(,"solver":"CampusActorAnimationJob","driving":)"+std::to_string(drivingPlayers)+
            R"(,"players":)"+photographyPlayback.ClockReport()+R"(,"resets":)"+std::to_string(actorRuntime.resets)+R"(,"seekResets":)"+std::to_string(seekResets)+
            R"(,"aoObserver":)"+(aoTarget?"true":"false")+
            R"(,"canvasObserver":)"+(canvasUpdateTarget?"true":"false")+
            R"(,"nativeAOCalls":)"+std::to_string(nativeAOCalls)+
            R"(,"canvasPoseChecks":)"+std::to_string(canvasPoseChecks)+
            R"(,"propPoseSamples":)"+std::to_string(propClock.samples)+
            R"(,"propPoseFallbacks":)"+std::to_string(propClock.missed)+
            R"(,"propPoseTime":)"+std::to_string(propClock.sampled)+
            R"(,"earlyPoseRepairs":)"+std::to_string(earlyPoseRepairs)+
            R"(,"aoRefreshes":)"+std::to_string(actorRuntime.aoRefreshes)+"}";
    }
    std::string SwingTimeReport() const {
        return engineLive ? R"({"source":"native","delta":null})" : swingTime.Report();
    }
    uint32_t PhotographyPosesRestored() const { return photographyPlayback.posesRestored; }
    uint32_t PhotographyPosesUnavailable() const { return photographyPlayback.posesUnavailable; }
    std::string SwingProbeReport(size_t offset, size_t count) const { return swingProbe.Report(offset, count); }
    void StopSwingProbe(UnityIl2CppBridge& il) { swingProbe.Stop(il, "stopped"); }
    bool ActorsActive() const { return bindingValid && std::any_of(bound.begin(), bound.end(), [](int id) { return id != 0; }); }
    const auto& Actors() const { return actors; }
    bool HasActor(int id) const {
        return std::any_of(actors.begin(), actors.end(), [&](const Actor& actor) { return actor.id == id; });
    }

    void ReleaseNativeHeightBinding(UnityIl2CppBridge& il) {
        auto& lease = nativeHeightBinding;
        auto* component = lease.component ? il.gcTarget(lease.component) : nullptr;
        if (ActorObjectAlive(il, component)) {
            void* actorArgs[]{lease.originalActor ? il.gcTarget(lease.originalActor) : nullptr};
            void* virtualArgs[]{lease.originalVirtualActor ? il.gcTarget(lease.originalVirtualActor) : nullptr};
            il.InvokeSetter(lease.setActor, component, actorArgs);
            il.InvokeSetter(lease.setVirtual, component, virtualArgs);
        }
        Release(il, lease.component);
        Release(il, lease.originalVirtualActor);
        Release(il, lease.originalActor);
        Release(il, lease.actor);
        lease = {};
    }

    bool PrepareSourceHeightController(UnityIl2CppBridge& il, const Shot& shot) {
        auto* lens = shot.lensComponent ? il.gcTarget(shot.lensComponent) : nullptr;
        auto* owner = lens ? il.Invoke(il.mComponentGetGo, lens) : nullptr;
        auto* go = owner ? il.FindClass("UnityEngine", "GameObject") : nullptr;
        auto* klass = go ? il.FindClass("Campus.Common", "CampusCinemachineHeightController") : nullptr;
        void* args[]{klass ? il.typeGetObject(il.classGetType(klass)) : nullptr};
        auto* get = klass ? il.FindMethodWithParams(go, "GetComponent", 1, "System.Type") : nullptr;
        auto* enabled = klass ? il.classGetMethod(klass, "get_enabled", 0) : nullptr;
        auto* controller = args[0] && get ? il.Invoke(get, owner, args) : nullptr;
        const bool available = controller && enabled && il.ReadBool(enabled, controller);
        auto& lease = nativeHeightBinding;
        const auto actorAt = [&](int slot) -> void* {
            if (!bindingValid || slot < 0 || slot >= static_cast<int>(bound.size()) || !bound[slot])
                return nullptr;
            const auto actor = std::find_if(actors.begin(), actors.end(),
                [&](const Actor& current) { return current.id == bound[slot]; });
            return actor != actors.end() && actor->controller ? il.gcTarget(actor->controller) : nullptr;
        };
        if (available && UseNativeCameraHeight() && lease.component && il.gcTarget(lease.component) == controller &&
            lease.actor && il.gcTarget(lease.actor) == actorAt(lease.slot)) {
            // A timeline rebind can restore the virtual target on the same component.
            void* actual{};
            if (lease.actorField && readField) readField(controller,lease.actorField,&actual);
            auto* virtualTarget=lease.getVirtual ? il.Invoke(lease.getVirtual,controller) : nullptr;
            if (!virtualTarget && actual==il.gcTarget(lease.actor)) return true;
            if (!virtualTarget || virtualTarget==il.gcTarget(lease.originalVirtualActor)) {
                void* clear[]{nullptr};
                void* target[]{il.gcTarget(lease.actor)};
                if ((!virtualTarget || il.InvokeSetter(lease.setVirtual,controller,clear)) &&
                    il.InvokeSetter(lease.setActor,controller,target)) return true;
            }
        }
        ReleaseNativeHeightBinding(il);
        if (!available) {
            auto* relativeClass = go ? il.FindClass("Campus.Common", "CampusCinemachineRelativeScaleController") : nullptr;
            void* relativeArgs[]{relativeClass ? il.typeGetObject(il.classGetType(relativeClass)) : nullptr};
            auto* relativeGet = relativeClass ? il.FindMethodWithParams(go, "GetComponent", 1, "System.Type") : nullptr;
            auto* relative = relativeArgs[0] && relativeGet ? il.Invoke(relativeGet, owner, relativeArgs) : nullptr;
            auto* relativeEnabled = relativeClass ? il.classGetMethod(relativeClass, "get_enabled", 0) : nullptr;
            return relative && relativeEnabled && il.ReadBool(relativeEnabled, relative);
        }
        if (!UseNativeCameraHeight()) return true;
        auto* getVirtual = il.classGetMethod(klass, "get_VirtualActorController", 0);
        auto* virtualActor = getVirtual ? il.Invoke(getVirtual, controller) : nullptr;
        auto* virtualClass = il.FindClass("Campus.Common", "CampusVirtualActorController");
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        auto* fieldOf = module ? reinterpret_cast<void*(*)(void*, const char*)>(
            GetProcAddress(module, "il2cpp_class_get_field_from_name")) : nullptr;
        auto* slotField = virtualClass && fieldOf ? fieldOf(virtualClass, "index") : nullptr;
        auto* actorField = fieldOf ? fieldOf(klass, "_campusActorController") : nullptr;
        auto* setActor = il.classGetMethod(klass, "SetActorController", 1);
        auto* setVirtual = il.classGetMethod(klass, "SetVirtualActorController", 1);
        if (!virtualActor || !slotField || !actorField || !readField || !setActor || !setVirtual) return true;
        int slot = -1;
        readField(virtualActor, slotField, &slot);
        auto* currentActor = actorAt(slot);
        if (!currentActor) return true;
        void* oldActor{};
        readField(controller, actorField, &oldActor);
        lease.component = il.gcNew(controller, false);
        lease.originalVirtualActor = il.gcNew(virtualActor, false);
        lease.originalActor = oldActor ? il.gcNew(oldActor, false) : nullptr;
        lease.actor = il.gcNew(currentActor, false);
        if (!lease.component || !lease.originalVirtualActor || (oldActor && !lease.originalActor) || !lease.actor) {
            if (lease.component) Release(il, lease.component);
            ReleaseNativeHeightBinding(il);
            return true;
        }
        lease.setActor = setActor;
        lease.setVirtual = setVirtual;
        lease.actorField=actorField;
        lease.getVirtual=getVirtual;
        lease.slot = slot;
        void* virtualArgs[]{nullptr};
        void* actorArgs[]{currentActor};
        if (!il.InvokeSetter(setVirtual, controller, virtualArgs) ||
            !il.InvokeSetter(setActor, controller, actorArgs))
            ReleaseNativeHeightBinding(il);
        return true;
    }

    bool DiscoverFocusVolumes(UnityIl2CppBridge& il, bool continuous = false) {
        const auto now = GetTickCount64();
        if (!focusVolumeClass || !DiscoveryDue(now, nextFocusVolumeProbe, continuous)) return false;
        nextFocusVolumeProbe = now + 500;
        Visit(il, focusVolumeClass, focusVolumeScene, [&](void* component, void*) {
            focusVolume.Add(il, component);
        }, true);
        Visit(il, focusVolume.ControllerClass(), focusVolumeScene, [&](void* controller, void*) {
            focusVolume.AddControllerVolumes(il, controller);
        }, true);
        return true;
    }

    void ReleaseCamera(UnityIl2CppBridge& il) {
        outputSample.pending=moviePending=false;
        cutClock=nullptr;
        RestoreOutputHeight(il);
        DropEndingView(il);
        if (engineCamera.started && !nativeCameraBinding && cameraDirector)
            il.Invoke(stop, il.gcTarget(cameraDirector));
        engineCamera.RestoreRate(il);
        engineCamera.Stopped();
        DropPanorama(il);
        panoramaForced=false;
        ReleaseNativeHeightBinding(il);
        nativeHeightSource = "none";
        nativeHeightApplied = false;
        nativeHeightOnlyPose = false;
        cameraSpotlights.Apply(il, nullptr);
        lightingProbe.DisconnectStageDepth();
        liveWind.ClearShotVolume(il);
        lightingProbe.Stop();
        cameraThread.store(0, std::memory_order_release);
        currentCameraValid = false;
        presentedShot = -1;
        if (cameraRenderTarget) {
            renderOwner.store(nullptr, std::memory_order_release);
            cameraHooks.release(cameraHooks.context, cameraRenderTarget);
            cameraRenderTarget = nullptr;
        }
        observingWrites = false;
        cameraBridge = nullptr;
        focusVolume.Restore(il);
        // The photography camera can see the imported timeline's volume layer too.
        // Only the Stage output should get the imported depth of field.
        if (DiscoverFocusVolumes(il) || stageOutput.Visible())
            focusVolume.SuppressStageDepth(il);
        letterbox.Clear(il);
        presentationFit.Clear(il);
        textureLetterbox = false;
        Release(il, photoUiRoot);
        nextPhotoUiProbe = 0;
        Release(il, photoOverlayRoot);
        nextPhotoOverlayProbe = 0;
        nativeFilmGate = false;
        usePresetDepth = true;
        volumeFocusConfirmed = false;
        if (stageOutput.Visible()) {
            backgroundCanvas.Apply(il, nullptr, backgroundTime);
            titanOverlay.Apply(il, nullptr);
        }
        if (nativeCameraBinding && cameraDirector && cinemachineTrack) {
            auto* director = il.gcTarget(cameraDirector);
            il.Invoke(stop, director);
            void* binding[]{il.gcTarget(cinemachineTrack)};
            il.InvokeSetter(clearBinding, director, binding);
            il.InvokeSetter(rebuild, director, nullptr);
        }
        if (nativeCameraBinding) {
            bool off = false;
            void* args[]{&off};
            for (const auto& shot : shots)
                if (shot.lensComponent) il.InvokeSetter(enableBrain, il.gcTarget(shot.lensComponent), args);
        }
        nativeCameraBinding = nativeCameraSample = authoredCameraSample = false;
        presetProjectionActive = false;
        presetLensSource = "idle";
        presetDisplayAspect = 0.f;
        stageOutput.Clear(il);
        if (actorOcclusionSetter) RestoreActorOcclusion(il);
        focusConfirmed = false;
        focusStatus = "idle";
        sampledFocusDistance = 0.f;
        Release(il, cameraHandle);
        Release(il, cameraTransform);
        cameraWatchdog = {};
        cameraBeginMs=cameraEndMs=0;
        cameraRenderWrites = 0;
        if ((outputBegins || sourceBegins) && cameraLog.write) {
            const auto msg = "[GakuStage] Camera audit outputBegins=" + std::to_string(outputBegins) +
                " repeatedSameFrame=" + (lastStageRenderFrame < 0 ? std::string("unknown") : std::to_string(repeatedStageBegins)) +
                " photoBegins=" + std::to_string(sourceBegins) + StageGpuUsage();
            cameraLog.write(cameraLog.context, GAKU_LOG_INFO, msg.c_str());
        }
        repeatedStageBegins = sourceBegins = outputBegins = 0;
        lastStageRenderFrame = -1;
        cameraOutputLogged = false;
        cameraLog = {};
        cameraShot = -1;
    }

    void Reset(UnityIl2CppBridge& il) {
        DisconnectPoseUpdates();
        fine={};
        if (!engineLive) stageFace.Clear(il, headHold);
        RestoreRailLegs(il);
        TickActorVisibility(il, false);
        initialResetComparison = {};
        firstEvaluation.Clear(il);
        lastActorSample.reset();
        actorLightLookAt.Reset(il);
        for (auto& anchor : actorLightAnchors) {
            RestoreActorLightAnchor(il, anchor);
            anchor.headConstraint.Reset(il);
            Release(il, anchor.target);
        }
        actorLightAnchors.clear();
        for (auto& slot:actorSweat) if (slot.target) RestoreSweat(il,slot);
        virtualCast.Reset(il);
        nativeHeadMask=alignedHeadMask=0;
        headCorrections=0;
        refreshVirtualCast=false;
        faceProbe = {};
        faceProbeFrame = nullptr;
        swingProbe.Stop(il, "stage_reset");
        waterEffects.Reset(il);
        actorProps.Reset(il);
        for(auto& item:cameraOverlays) Release(il,item.handle);
        overlayCorrections=0;
        cameraOverlays.clear();
        overlaySynced=overlayLastActive=0;
        sweatParticles.Clear(il);
        for (auto& slot : actorSweat) RestoreSweat(il, slot);
        actorSweat = {};
        activeSweat = -1.f;
        if (sweatOwner == this) sweatOwner = nullptr;
        if (sweatSetterAddress) sweatHooks.release(sweatHooks.context, std::exchange(sweatSetterAddress, nullptr));
        sweatBridge = nullptr;
        Release(il, sweatType);
        ReleaseCamera(il);
        for(auto& item:ending.entries) {
            Release(il,item.camera);
            Release(il,item.director);
            Release(il,item.cart);
        }
        ending={};
        ReleaseStageShadows(il);
        focusVolume.Clear(il);
        backgroundCanvas.Clear(il);
        titanOverlay.Clear(il);
        stageSubtitle.Clear(il);
        stageSubtitleChinese.Clear(il);
        casterAudit.Restore(il);
        directional.Reset(il);
        cameraSpotlights.Reset(il);
        cameraSpotlightsEnabled = false;
        Release(il, lightShaft);
        shaftEnabled = false;
        shaftIntensity = -1.f;
        auditCast = {};
        nextCasterProbe = 0;
        monitorTextureReady = false;
        SetMonitorActor(il, nullptr);
        Release(il, monitorCamera);
        directorTracks={};
        liveWind.Release(il);
        sampleNs=photographyPlayback.physicsNs=photographyPlayback.physicsSamples=0;
        RestoreSources(il,monitorSources,true);
        DropPanorama(il);
        for(auto& handle:panorama) Release(il,handle);
        exclusiveUnit=0;
        panoramaMask=panoramaChoice=0;
        panoramaForced=panoramaChange=false;
        monitorLinks.Clear(il);
        virtualActorEffect.Clear(il);
        virtualActorEffectEnabled = false;
        focusVolumeScene = 0;
        focusVolumeClass = nullptr;
        nextFocusVolumeProbe = 0;
        CancelPhotographyPreparation(il);
        swingTime.CastChanged();
        for (auto& lease : placementLeases) ReleasePlacement(il, lease);
        layout.Load(nullptr);
        endlessDancePlacement = false;
        actorProportion = {};
        unitProportionScales = {};
        proportionReferenceCharacter.clear();
        suitcaseStage=false;
        propClock={};
        proportionAllSlots = false;
        actorProportionEnabled = allActorSlotsEnabled;
        manualScale = {};
        nativeCameraHeightEnabled = true;
        actorLightMovementSlots = 0;
        probeCostumeRhapsodySpotlight = false;
        if (ActorReady()) ConfigureActors(il, {});
        if (engineLive) {
            // A failed mount may already have lost its director.
            stageFace.Capture(il, headHold, 0.);
            ReleaseEngineCast(il);
            stageFace.Clear(il, headHold);
        }
        Release(il, engineLayout);
        engineLayoutSlots = {};
        engineLayoutSetter = nullptr;
        engineLive = false;
        liveBinder = nullptr;
        engineWindSources = 0;
        lastWindRoute=~0u;
        engineTransport = engineCamera = {};
        RestoreStageActorIk(il);
        unit005ActorIk = false;
        setupStageIk = resetStageIk = nullptr;
        photographyPlayback.ReleaseAll(il);
        actorRuntime={}; usePlayerClock=true; drivingPlayers=false; heldSamples=poseSamples=seekResets=0;
        actorRigMotions.Clear(il);
        for (auto& face : liveFaces) ClearLiveFace(il, face);
        actorFaceVariants.Clear(il);
        actorMotionVariants.Clear(il);
        selectedFaces = {L"auto", L"auto", L"auto"};
        nativeVocalFaces = {};
        boundFaces = {};
        forceAuthoredMotion = boundAuthoredMotion = {};
        headHold.Clear(il);
        pupilControl.Reset(il);
        ReleaseSceneDrivers(il);
        if (cameraDirector) il.Invoke(stop, il.gcTarget(cameraDirector));
        hifTimeline.Clear(il, actorDirector ? il.gcTarget(actorDirector) : nullptr);
        Release(il, actorDirector);
        Release(il, cameraDirector);
        Release(il, cinemachineTrack);
        for (auto& track : tracks) Release(il, track);
        for (auto& track : hifMotionTracks) Release(il, track);
        for (auto& shot : shots) {
            Release(il, shot.transform);
            Release(il, shot.lensComponent);
            Release(il, shot.focusTarget);
            Release(il, shot.focusReference);
            Release(il, shot.focusConstraint);
            Release(il, shot.focusConstraintSource);
        }
        shots.clear();
        nativeRenderShadows = false;
        cameraBound = hifCameraReady = false;
        hifCameras = {};
        venueCameraMotion = {};
        venueCameraMotionReady = false;
        ClearActors(il);
        actorSession = 0;
        discoveredScene = 0;
        probeTicks = 0;
        bindingValid = false;
        bound = {};
    }

    void Bind(UnityIl2CppBridge& il, int scene, const GakuMotion::jsonlite::Value& profile,
              const std::filesystem::path& gameRoot, const std::vector<void*>& dependencies,
              const char** hifError, NativeLiveBinder* binder = nullptr) {
        Reset(il);
        liveBinder = binder;
        engineLive = binder != nullptr;
        auto* director = il.FindClass("UnityEngine.Playables", "PlayableDirector");
        auto* timeline = il.FindClass("UnityEngine.Timeline", "TimelineAsset");
        auto* goClass = il.FindClass("UnityEngine", "GameObject");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* camera = il.FindClass("UnityEngine", "Camera");
        if (!director || !timeline || !goClass || !transform || !camera) return;
        stop = il.classGetMethod(director, "Stop", 0);
        rebuild = il.classGetMethod(director, "RebuildGraph", 0);
        evaluate = il.classGetMethod(director, "Evaluate", 0);
        setTime = il.classGetMethod(director, "set_time", 1);
        auto* getAsset = il.classGetMethod(director, "get_playableAsset", 0);
        auto* getTrack = il.classGetMethod(timeline, "GetOutputTrack", 1);
        auto* getTrackCount = il.classGetMethod(timeline, "get_outputTrackCount", 0);
        setBinding = il.classGetMethod(director, "SetGenericBinding", 2);
        clearBinding = il.classGetMethod(director, "ClearGenericBinding", 1);
        getTransform = il.classGetMethod(goClass, "get_transform", 0);
        getPosition = il.classGetMethod(transform, "get_position", 0);
        getRotation = il.classGetMethod(transform, "get_rotation", 0);
        setPose = il.classGetMethod(transform, "SetPositionAndRotation", 2);
        getBoneLocalScale = il.classGetMethod(transform, "get_localScale", 0);
        readScalePivot = il.classGetMethod(transform,"get_localPosition",0);
        writeScalePivot = il.classGetMethod(transform,"set_localPosition",1);
        inverseLayoutVector = il.FindMethodWithParams(transform,"InverseTransformVector",1,"Vector3");
        getBoneWorldScale = il.classGetMethod(transform, "get_lossyScale", 0);
        setBoneLocalScale = il.classGetMethod(transform, "set_localScale", 1);
        cameraGetParent = proportionGetParent = il.classGetMethod(transform, "get_parent", 0);

        cameraInversePoint = il.FindMethodWithParams(transform, "InverseTransformPoint", 1, "Vector3");
        cameraTransformPoint = il.FindMethodWithParams(transform, "TransformPoint", 1, "Vector3");
        cameraSetLocalPose = il.FindMethodWithParams(transform, "SetLocalPositionAndRotation", 2, "Vector3", "Quaternion");
        getFov = il.classGetMethod(camera, "get_fieldOfView", 0);
        setFov = il.classGetMethod(camera, "set_fieldOfView", 1);
        getProjection = il.classGetMethod(camera, "get_projectionMatrix", 0);
        setProjection = il.FindMethodWithParams(camera, "set_projectionMatrix", 1, "Matrix4x4");
        resetProjection = il.classGetMethod(camera, "ResetProjectionMatrix", 0);
        getPixelWidth = il.classGetMethod(camera, "get_pixelWidth", 0);
        if (auto* rect = il.FindClass("UnityEngine", "RectTransform"))
            getPresentationRect = il.classGetMethod(rect, "get_rect", 0);
        getPixelHeight = il.classGetMethod(camera, "get_pixelHeight", 0);
        setPhysicalCamera = il.classGetMethod(camera, "set_usePhysicalProperties", 1);
        getPhysicalCamera = il.classGetMethod(camera, "get_usePhysicalProperties", 0);
        getSensorSize = il.classGetMethod(camera, "get_sensorSize", 0);
        setSensorSize = il.classGetMethod(camera, "set_sensorSize", 1);
        setOutputPosition=il.classGetMethod(transform,"set_position",1);
        setCameraFocalLength = il.classGetMethod(camera, "set_focalLength", 1);
        getCameraFocalLength = il.classGetMethod(camera, "get_focalLength", 0);
        auto* screen = il.FindClass("UnityEngine", "Screen");
        getScreenWidth = screen ? il.classGetMethod(screen, "get_width", 0) : nullptr;
        getScreenHeight = screen ? il.classGetMethod(screen, "get_height", 0) : nullptr;
        getCameraRect = il.classGetMethod(camera, "get_rect", 0);
        setCameraRect = il.FindMethodWithParams(camera, "set_rect", 1, "UnityEngine.Rect");
        setCameraAspect = il.FindMethodWithParams(camera, "set_aspect", 1, "Single");
        resetCameraAspect = il.classGetMethod(camera, "ResetAspect", 0);
        // Original Live sensor gate, measured by Motion's 16:9 lens probe. Older stage profiles omit it.
        liveLensAspect = profile.FloatPath("liveLensAspect", 2.35f);
        liveLensSensorHeight = profile.FloatPath("liveLensSensorHeight", 24.f);
        if (const auto* shadows = profile.Find("cameraRenderShadows"); shadows && shadows->IsBool())
            nativeRenderShadows = shadows->boolValue;
        if (auto* additionalCamera = il.FindClass("UnityEngine.Rendering.Universal", "UniversalAdditionalCameraData")) {
            getRenderShadows = il.classGetMethod(additionalCamera, "get_renderShadows", 0);
            setRenderShadows = il.classGetMethod(additionalCamera, "set_renderShadows", 1);
        }
        auto* unityObject = il.FindClass("UnityEngine", "Object");
        auto* quaternion = il.FindClass("UnityEngine", "Quaternion");
        objectAlive = unityObject ? il.classGetMethod(unityObject, "op_Implicit", 1) : nullptr;
        eulerMethod = quaternion ? il.FindMethodWithParams(quaternion, "Euler", 1, "Vector3") : nullptr;
        layout.Load(profile.Find("actorLayout"));
        unit005ActorIk = profile.StringPath("stage", "") == "env_3d_live_unit005-00-noon";
        if (unit005ActorIk) {
            auto* controller = il.FindClass("Campus.Common", "CampusActorController");
            setupStageIk = controller ? il.classGetMethod(controller, "SetupAllIKGoalToOverrideTarget", 0) : nullptr;
            resetStageIk = controller ? il.classGetMethod(controller, "ResetAllIKGoalToOriginalTarget", 0) : nullptr;
        }
        endlessDancePlacement = profile.StringPath("stage", "") == "env_3d_live_all014-00-night" &&
            profile.StringPath("timeline", "") == "tln_live_all-014-stage-performance.bundle";
        suitcaseStage=profile.StringPath("stage","")=="env_3d_live_hkne001-00-noon";
        const auto* proportion = profile.Find("actorProportion");
        actorProportion = ActorProportion::Load(proportion, static_cast<int>(nativeActorSlots));
        if (!proportion) {
            const auto stage = profile.StringPath("stage", "");
            const auto unitCast = UnitProportionCast(stage);
            const auto [owner, reference] = SoloProportionReference(stage);
            if (!unitCast.front().empty()) {
                std::transform(unitCast.begin(), unitCast.end(), unitProportionScales.begin(),
                    CharacterProportionReference);
                actorProportion = {0, unitProportionScales.front()};
            } else if (!owner.empty()) {
                actorProportion = {0, reference};
                proportionReferenceCharacter = owner;
            } else {
                bool sourceHeight = false;
                for (const auto* type : {"CampusCinemachineHeightController", "CampusCinemachineRelativeScaleController"}) {
                    auto* klass = il.FindClass("Campus.Common", type);
                    auto* enabled = klass ? il.classGetMethod(klass, "get_enabled", 0) : nullptr;
                    if (!enabled) continue;
                    Visit(il, klass, scene, [&](void* component, void*) {
                        sourceHeight |= il.ReadBool(enabled, component);
                    }, true);
                }
                if (!sourceHeight) {
                    actorProportion = {0, sharedLiveReferenceScale};
                    proportionAllSlots = !endlessDancePlacement;
                }
            }
        }
        headHold.Resolve(il);
        stageFace.Resolve();
        all008Face = profile.StringPath("timeline", "") == "tln_live_all-008-stage-performance.bundle";
        firstSongBokeh = profile.StringPath("stage", "") == "env_3d_live_all001-00-noon";
        lastDepthFrame = -1;
        const auto lightingTimeline = profile.StringPath("timeline", "");
        actorLightMovementSlots = ActorLightMovementSlots(lightingTimeline);
        probeCostumeRhapsodySpotlight = lightingTimeline == "tln_live_all-005-stage-performance.bundle";
        BindActorLightAnchors(il, scene, profile.Find("actorLightAnchors"));
        cameraSpotlights.Bind(il, scene, lightingTimeline);
        actorLightLookAt.Bind(il, scene, profile.Find("actorLightLookAt"));
        if (auto* time = il.FindClass("UnityEngine", "Time"))
            faceProbeFrame = il.classGetMethod(time, "get_frameCount", 0);
        pupilControl.Resolve(il);
        if (!stop || !rebuild || !evaluate || !setTime || !getTransform) return;
        auto* volume = il.FindClass("UnityEngine.Rendering", "Volume");
        if (focusVolume.Resolve(il, volume)) {
            focusVolumeClass = volume;
            focusVolumeScene = scene;
        }
        if (const auto* definition = profile.Find("directionalLight"); definition && definition->IsObject()) {
            const auto name = definition->StringPath("light", "");
            auto* lightClass = il.FindClass("UnityEngine", "Light");
            if (lightClass) {
                getShaftEnabled = il.classGetMethod(lightClass, "get_isActiveAndEnabled", 0);
                getShaftIntensity = il.classGetMethod(lightClass, "get_intensity", 0);
                Visit(il, lightClass, scene, [&](void* component, void* go) {
                    const auto label = Name(il, go);
                    if (label == std::wstring(name.begin(), name.end()))
                        directional.Bind(il, component, go, *definition);
                    if (label == L"LightShaft" && !lightShaft)
                        lightShaft = il.gcNew(component, false);
                });
            }
        }
        // all-004 Monitor/Chare_Monitor clip 154 has physical focal keys only.
        monitorUsesPhysicalLens = profile.StringPath("stage", "") == "env_3d_live_all004-00-noon";
        if (engineLive) BindEngineLive(il, director, scene);
        else {
            liveWind.Bind(il,[&](void* cls,auto visit){Visit(il,cls,scene,visit,true);});
            liveWind.BindClock(il);
        }
        if (profile.BoolPath("offscreenMonitor", false)) {
            monitorGetTexture = il.classGetMethod(camera, "get_targetTexture", 0);
            auto* rt = il.FindClass("UnityEngine", "RenderTexture");
            monitorTextureCreated = rt ? il.classGetMethod(rt, "IsCreated", 0) : nullptr;
            if (monitorGetTexture && monitorTextureCreated)
                Visit(il, camera, scene, [&](void* component, void* go) {
                    if (!monitorCamera && Name(il, go) == L"Monitor" && il.Invoke(monitorGetTexture, component))
                        monitorCamera = il.gcNew(component, false);
                });
        }
        monitorLinks.Resolve(il,scene);
        auto visitEffects=[&](void* klass,const auto& visit){Visit(il,klass,scene,visit,true);};
        monitorLinks.DiscoverEffects(il,lightingTimeline,visitEffects);
        if(lightingTimeline=="tln_live_all-003-stage-performance.bundle")
            waterEffects.Bind(il,visitEffects,[&](void* go){return Name(il,go);});
        virtualActorEffectEnabled = profile.StringPath("stage", "") == "env_3d_live_all011-00-night";
        if (monitorCamera) {
            auto* imageClass = il.FindClass("Campus.Live.Monitor", "Monitor3DImage");

            const actor_parameter_probe::Reflection reflect;
            Visit(il, imageClass, scene, [&](void* image, void*) {
                auto* source=reflect.Object(image,"targetCamera");
                BindCameraSource(il,source,scene,reflect,monitorSources);
                monitorLinks.Discover(il,image,source,reflect);
            }, true);
        }
        if (engineLive && profile.BoolPath("nativeVocalSources",false)) {
            virtualCast.Resolve(il,*liveBinder,scene);
            monitorLinks.DelegateTo(il,[&](void* root){return virtualCast.Manages(il,root);});
        }
        const auto overlay = profile.StringPath("nativeOverlayCanvas", "");
        if (!overlay.empty()) {
            auto* canvasClass = il.FindClass("UnityEngine", "Canvas");
            const std::wstring name(overlay.begin(), overlay.end());
            Visit(il, canvasClass, scene, [&](void* component, void* go) {
                if (Name(il, go) == name) titanOverlay.Bind(il, component, canvasClass);
            }, true);
        }
        const auto authoredCanvas = profile.StringPath("backgroundCanvas", "");
        if (!authoredCanvas.empty()) {
            backgroundCanvas.ExpectCanvas();
            auto* canvasClass = il.FindClass("UnityEngine", "Canvas");
            const std::wstring name(authoredCanvas.begin(), authoredCanvas.end());
            Visit(il, canvasClass, scene, [&](void* component, void* go) {
                if (Name(il, go) == name) backgroundCanvas.Bind(il, component, go, canvasClass, camera, profile, gameRoot);
            }, true);
        }
        Visit(il, director, scene, [&](void* component, void* go) {
            const auto name = Name(il, go);
            if(engineLive && engineWindSources)
                liveWind.BindWindows(il,component,timeline,getAsset,getTrackCount,getTrack);
            if (name == L"Actor" && !actorDirector) actorDirector = il.gcNew(component, false);
            if (name == L"Camera" && !cameraDirector) cameraDirector = il.gcNew(component, false);
        });
        if (profile.FloatPath("hifActorDuration", 0.f) > 0.f && actorDirector &&
            getAsset && getTrack && getTrackCount && setBinding && clearBinding) {
            auto* activeDirector = il.gcTarget(actorDirector);
            if (const auto* error = hifTimeline.Build(il, activeDirector, profile, dependencies)) {
                if (hifError) *hifError = error;
                return;
            }
            auto* asset = il.Invoke(getAsset, activeDirector);
            const int count = std::clamp(il.ReadValue<int>(getTrackCount, asset), 0, 256);
            for (int index = 0; asset && index < count; ++index) {
                void* args[]{&index};
                auto* track = il.Invoke(getTrack, asset, args);
                if (!track) continue;
                const auto name = Name(il, track);
                for (size_t motion = 0; motion < hifMotionTracks.size(); ++motion) {
                    if (!hifMotionTracks[motion] && name == std::wstring(L"HIF Motion ") + wchar_t(L'A' + motion))
                        hifMotionTracks[motion] = il.gcNew(track, false);
                }
            }
            if (!SelectHifMotion(il, 0) && hifError) *hifError = "原生角色动作输出未就绪";
        }
        const auto* actorSpecs = profile.Find("actorTracks");
        if (actorDirector && getAsset && getTrack && getTrackCount && setBinding && clearBinding &&
            actorSpecs && actorSpecs->IsArray() && actorSpecs->Size() <= tracks.size()) {
            auto* asset = il.Invoke(getAsset, il.gcTarget(actorDirector));
            const int count = std::clamp(il.ReadValue<int>(getTrackCount, asset), 0, 256);
            for (int index = 0; asset && index < count; ++index) {
                void* args[]{&index};
                auto* track = il.Invoke(getTrack, asset, args);
                if (!track) continue;
                const auto actual = Name(il, track);
                for (size_t slot = 0; slot < actorSpecs->Size(); ++slot) {
                    const auto name = actorSpecs->arrayItems[slot].AsString("");
                    if (!name.empty() && !tracks[slot] && actual == std::wstring(name.begin(), name.end())) {
                        tracks[slot] = il.gcNew(track, false);
                        break;
                    }
                }
            }
        }
        if(auto* overlay=il.FindClass("Campus.Common.Live","CampusLiveCameraOverlay")) {
            overlayCameraUpdated=il.FindMethodWithParams(overlay,"OnCameraUpdated",1,"CinemachineBrain");
            auto* behaviour=il.FindClass("UnityEngine","Behaviour");
            overlayActive=behaviour?il.classGetMethod(behaviour,"get_isActiveAndEnabled",0):nullptr;
            overlayForward=il.classGetMethod(transform,"get_forward",0);
            overlayNear=il.classGetMethod(camera,"get_nearClipPlane",0);
            auto mod=GetModuleHandleW(L"GameAssembly.dll");
            auto field=mod?reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(mod,"il2cpp_class_get_field_from_name")):nullptr;
            auto read=mod?reinterpret_cast<void(*)(void*,void*,void*)>(GetProcAddress(mod,"il2cpp_field_get_value")):nullptr;
            auto* offsetField=field?field(overlay,"_offset"):nullptr;
            if(overlayCameraUpdated && overlayActive)
                Visit(il,overlay,scene,[&](void* component,void*) {
                    float offset=NAN;
                    if(read && offsetField) read(component,offsetField,&offset);
                    if(auto* pin=il.gcNew(component,false)) cameraOverlays.push_back({pin,offset});
                },true);
        }
        sweatParticles.Bind(il, [&](void* klass, const auto& visit) {
            Visit(il, klass, scene, visit, true);
        });
        if (const auto* weights = profile.Find("actorSweat")) {
            const auto loadSweat = [&](const auto& weight) {
                const int slot = weight.IntPath("slot", -1);
                if (slot >= 0 && slot < static_cast<int>(actorSweat.size()) &&
                    weight.StringPath("property", "") == "_sweatWeight")
                    actorSweat[slot].curve.Load(weight.Find("keys"));
            };
            if (weights->IsObject()) loadSweat(*weights);
            if (weights->IsArray())
                for (const auto& weight : weights->arrayItems) loadSweat(weight);
            auto* actorClass = il.FindClass("Campus.Common", "CampusActorController");
            auto* goClass = il.FindClass("UnityEngine", "GameObject");
            if (actorClass && goClass && objectAlive &&
                std::any_of(actorSweat.begin(), actorSweat.end(), [](const auto& slot) { return slot.curve.HasKeys(); })) {
                sweatGetComponent = il.FindMethodWithParams(goClass, "GetComponent", 1, "System.Type");
                sweatGet = il.classGetMethod(actorClass, "get_SweatWeight", 0);
                sweatSet = il.FindMethodWithParams(actorClass, "set_SweatWeight", 1, "Single");
                if (auto* type = il.typeGetObject(il.classGetType(actorClass));
                    type && sweatGetComponent && sweatGet && sweatSet)
                    sweatType = il.gcNew(type, false);
            }
        }
        if (const auto* cameras = profile.Find("hifCameras");
            HifActorReady() && cameras && cameras->IsArray() && cameras->Size() == hifCameras.size()) {
            hifCameraReady = true;
            for (size_t i = 0; i < hifCameras.size(); ++i) {
                auto& shot = hifCameras[i];
                const auto& definition = cameras->arrayItems[i];
                const auto* pose = definition.Find("pose");
                const bool correctPose = pose && pose->IsArray() && pose->Size() == shot.poseCurves.size();
                hifCameraReady &= correctPose && shot.focalCurve.Load(definition.Find("focalLength"));
                if (correctPose)
                    for (size_t channel = 0; channel < shot.poseCurves.size(); ++channel)
                        hifCameraReady &= shot.poseCurves[channel].Load(pose->At(channel));
            }
            cameraBound = hifCameraReady;
        }
        if (const auto* motion = profile.Find("venueCameraMotion"); motion && motion->IsObject()) {
            const auto* pose = motion->Find("pose");
            if (pose && pose->IsArray() && pose->Size() == venueCameraMotion.poseCurves.size()) {
                venueCameraMotionReady = venueCameraMotion.focalCurve.Load(motion->Find("focalLength"));
                for (size_t i = 0; i < venueCameraMotion.poseCurves.size(); ++i)
                    venueCameraMotionReady &= venueCameraMotion.poseCurves[i].Load(pose->At(i));
                cameraBound |= venueCameraMotionReady;
            }
        }
        const bool endingRig=engineLive && profile.IntPath("endingCameraCount",0)==6;
        const auto* manifest = profile.Find("cameraShots");
        if (!cameraDirector || !cameraSetLocalPose || !cameraGetParent || !cameraInversePoint ||
            !setFov || !getPosition || !getRotation || !getFov ||
            !manifest || !manifest->IsArray() || (!endingRig && !manifest->Size()) || manifest->Size() > 512) return;
        auto* cameraClass = il.FindClass("Cinemachine", "CinemachineVirtualCamera");
        auto* brainClass = il.FindClass("Cinemachine", "CinemachineBrain");
        auto* cineTrackClass = il.FindClass("", "CinemachineTrack");
        auto* lensClass = il.FindClass("Cinemachine", "LensSettings");
        auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
        auto* focusClass = il.FindClass("VL", "VLCinemachineFocusPoint");
        if (brainClass && cineTrackClass && assembly && getAsset && getTrack && getTrackCount && setBinding && clearBinding) {
            const auto objectClass = reinterpret_cast<void*(*)(void*)>(GetProcAddress(assembly, "il2cpp_object_get_class"));
            const auto field = reinterpret_cast<void*(*)(void*, const char*)>(GetProcAddress(assembly, "il2cpp_class_get_field_from_name"));
            writeField = reinterpret_cast<decltype(writeField)>(GetProcAddress(assembly, "il2cpp_field_set_value"));
            enableBrain = il.classGetMethod(brainClass, "set_enabled", 1);
            manualBrainUpdate = il.classGetMethod(brainClass, "ManualUpdate", 0);
            brainOutput = il.classGetMethod(brainClass, "get_OutputCamera", 0);
            activeVirtualCamera = il.classGetMethod(brainClass, "get_ActiveVirtualCamera", 0);
            activeBlend = il.classGetMethod(brainClass, "get_IsBlending", 0);
            playCameraGraph = il.classGetMethod(director, "Play", 0);
            rebindCameraOutputs = il.classGetMethod(director, "RebindPlayableGraphOutputs", 0);
            brainUpdateMode = field ? field(brainClass, "m_UpdateMethod") : nullptr;
            auto* asset = il.Invoke(getAsset, il.gcTarget(cameraDirector));
            if (asset && objectClass && writeField && brainUpdateMode && enableBrain && manualBrainUpdate &&
                brainOutput && activeVirtualCamera && activeBlend && playCameraGraph) {
                // The original timeline can keep an inactive cut track before the
                // selected one. Respect the game's hierarchy, including muted groups.
                auto* trackType = il.FindClass("UnityEngine.Timeline", "TrackAsset");
                auto* muted = trackType ? il.classGetMethod(trackType, "get_mutedInHierarchy", 0) : nullptr;
                const int count = std::clamp(il.ReadValue<int>(getTrackCount, asset), 0, 512);
                for (int index = 0; index < count; ++index) {
                    void* args[]{&index};
                    auto* track = il.Invoke(getTrack, asset, args);
                    if (track && objectClass(track) == cineTrackClass && !(muted && il.ReadBool(muted, track))) {
                        cinemachineTrack = il.gcNew(track, false);
                        break;
                    }
                }
            }
        }
        void *focusTargetField = nullptr, *focusOffsetField = nullptr;
        if (cameraClass && lensClass && assembly) {
            auto fieldOf = reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(assembly,"il2cpp_class_get_field_from_name"));
            boxField = reinterpret_cast<void*(*)(void*,void*)>(GetProcAddress(assembly,"il2cpp_field_get_value_object"));
            readField = reinterpret_cast<void(*)(void*,void*,void*)>(GetProcAddress(assembly,"il2cpp_field_get_value"));
            readObjectField = reinterpret_cast<void*(*)(void*,void*)>(GetProcAddress(assembly,"il2cpp_field_get_value_object"));
            if (fieldOf) {
                if (focusClass) {
                    focusTargetField = fieldOf(focusClass, "target");
                    focusOffsetField = fieldOf(focusClass, "offset");
                }
                lensField = fieldOf(cameraClass, "m_Lens");
                focalLengthField = fieldOf(lensClass, "FocalLength");
                monitorFovField = fieldOf(lensClass, "FieldOfView");
            }
        }
        if(endingRig) {
            BindEndingRig(il,scene,brainClass,cameraClass,getAsset);
            return;
        }
        std::vector<std::pair<std::wstring, void*>> focusPoints;
        if (focusTargetField && focusOffsetField && readField && readObjectField)
            Visit(il, focusClass, scene, [&](void* component, void* go) {
                focusPoints.emplace_back(Name(il, go), component);
            });
        std::vector<std::pair<std::wstring, void*>> lenses;
        Visit(il, cameraClass, scene, [&](void* component, void* go) { lenses.emplace_back(Name(il, go), component); });
        BindPanorama(il,scene,profile.StringPath("timeline",""),lenses);
        auto* animator = il.FindClass("UnityEngine", "Animator");
        std::vector<std::pair<std::wstring, void*>> transforms;
        Visit(il, animator, scene, [&](void*, void* go) {
            auto name = Name(il, go);
            if (auto* tr = il.Invoke(getTransform, go)) transforms.emplace_back(std::move(name), tr);
        });
        std::vector<std::pair<std::vector<std::wstring>, void*>> sourceTargets;
        const auto stage = profile.StringPath("stage", "");
        const auto wantTarget = [&](std::vector<std::wstring> names) {
            if (std::none_of(sourceTargets.begin(), sourceTargets.end(),
                [&](const auto& entry) { return entry.first == names; }))
                sourceTargets.emplace_back(std::move(names), nullptr);
        };
        const auto virtualAnchorPath = [](int slot, std::string_view anchor) {
            return std::vector<std::wstring>{L"VirtualActor_0" + std::to_wstring(slot),
                std::wstring(anchor.begin(), anchor.end())};
        };
        for (const auto& row : manifest->arrayItems) {
            const auto* focus = row.Find("focus");
            const auto* path = focus ? focus->Find("path") : nullptr;
            if (!path || !path->IsArray() || !path->Size() || path->Size() > 32) continue;
            std::vector<std::wstring> names;
            for (const auto& name : path->arrayItems) {
                if (name.IsString()) names.emplace_back(name.stringValue.begin(), name.stringValue.end());
            }
            if (names.size() == path->Size()) wantTarget(std::move(names));
        }
        for (const auto& binding : authoredActorFocus) {
            if (binding.stage == stage) wantTarget(virtualAnchorPath(binding.slot, binding.anchor));
        }
        if (!sourceTargets.empty()) {
            Visit(il, transform, scene, [&](void* component, void* go) {
                const auto label = Name(il, go);
                for (auto& [path, target] : sourceTargets) {
                    if (target || path.back() != label) continue;
                    void* parent = component;
                    bool exact = true;
                    for (auto it = path.rbegin(); it != path.rend(); ++it) {
                        auto* owner = parent ? il.Invoke(il.mComponentGetGo, parent) : nullptr;
                        if (!owner || Name(il, owner) != *it) { exact = false; break; }
                        parent = il.Invoke(cameraGetParent, parent);
                    }
                    if (exact && !parent) target = component;
                }
            }, true);
        }
        auto* constraintClass = il.FindClass("UnityEngine.Animations", "PositionConstraint");
        auto* constraintType = constraintClass ? il.typeGetObject(il.classGetType(constraintClass)) : nullptr;
        auto* gameObjectClass = il.FindClass("UnityEngine", "GameObject");
        focusObjectActive = gameObjectClass ? il.classGetMethod(gameObjectClass, "get_activeInHierarchy", 0) : nullptr;
        auto* getConstraint = constraintType && gameObjectClass ?
            il.FindMethodWithParams(gameObjectClass, "GetComponent", 1, "System.Type") : nullptr;
        auto* getConstraintOffset = constraintClass ? il.classGetMethod(constraintClass, "get_translationOffset", 0) : nullptr;
        auto* getConstraintActive = constraintClass ? il.classGetMethod(constraintClass, "get_constraintActive", 0) : nullptr;
        auto* getConstraintEnabled = constraintClass ? il.classGetMethod(constraintClass, "get_enabled", 0) : nullptr;
        auto* getConstraintAxis = constraintClass ? il.classGetMethod(constraintClass, "get_translationAxis", 0) : nullptr;
        auto* getConstraintWeight = constraintClass ? il.classGetMethod(constraintClass, "get_weight", 0) : nullptr;
        focusApi = {constraintClass ? il.classGetMethod(constraintClass, "get_sourceCount", 0) : nullptr,
                    constraintClass ? il.FindMethodWithParams(constraintClass, "GetSource", 1, "Int32") : nullptr,
                    getConstraintActive, getConstraintEnabled, getConstraintAxis, getConstraintWeight, getConstraintOffset};
        for (const auto& row : manifest->arrayItems) {
            const auto name = row.StringPath("name", "");
            const auto it = std::find_if(transforms.begin(), transforms.end(), [&](const auto& item) {
                return item.first == std::wstring(name.begin(), name.end());
            });
            const auto* a = row.Find("start");
            const auto* b = row.Find("end");
            const float fov = row.FloatPath("fov", -1.f);
            const float focalLength = row.FloatPath("focalLength", -1.f);
            if (it == transforms.end() || !a || !b || !std::isfinite(fov) || fov < 1 || fov > 170 ||
                !std::isfinite(focalLength) || focalLength <= 0) break;
            const double start = a->AsDouble(-1), end = b->AsDouble(-1);
            if (!std::isfinite(start) || !std::isfinite(end) || start < 0 || end <= start ||
                (!shots.empty() && start <= shots.back().start)) break;
            auto* handle = il.gcNew(it->second, false);
            if (!handle) break;
            const auto lens = std::find_if(lenses.begin(), lenses.end(), [&](const auto& entry) {
                return entry.first == it->first;
            });
            const auto focus = std::find_if(focusPoints.begin(), focusPoints.end(), [&](const auto& entry) {
                return entry.first == it->first;
            });
            void* focusHandle = nullptr;
            float focusOffset = 0.f;
            if (focus != focusPoints.end()) {
                readField(focus->second, focusOffsetField, &focusOffset);
                void* target = nullptr;
                readField(focus->second, focusTargetField, &target);
                if (target && std::isfinite(focusOffset)) focusHandle = il.gcNew(target, false);
            }
            int focusSlot = -1;
            auto focusAnchor = FocusAnchor::Stage;
            void* focusReference = nullptr;
            bool relativeFocus = false, portraitMarker = false;
            Vec actorFocusWorldOffset{};
            void *focusConstraint{}, *focusConstraintSource{};
            bool virtualActorFocus = false;
            if (const auto* focusSpec = row.Find("focus")) {
                std::vector<std::wstring> path;
                focusOffset = focusSpec->FloatPath("offset", NAN);
                if (const auto* parts = focusSpec->Find("path"); parts && parts->IsArray()) {
                    for (const auto& part : parts->arrayItems) {
                        if (!part.IsString()) { path.clear(); break; }
                        path.emplace_back(part.stringValue.begin(), part.stringValue.end());
                    }
                }
                const auto join = [](const std::vector<std::wstring>& pieces) {
                    std::wstring pathText;
                    for (const auto& part : pieces) {
                        if (!pathText.empty()) pathText += L'/';
                        pathText += part;
                    }
                    return pathText;
                };
                const auto findPath = [&](const std::vector<std::wstring>& requested) -> void* {
                    auto it = std::find_if(sourceTargets.begin(), sourceTargets.end(),
                        [&](const auto& entry) { return entry.first == requested; });
                    return it == sourceTargets.end() ? nullptr : it->second;
                };
                if (auto* point = findPath(path); point && std::isfinite(focusOffset)) {
                    Release(il, focusHandle);
                    focusHandle = il.gcNew(point, false);
                }
                for (size_t part = 0; part + 1 < path.size(); ++part) {
                    const auto& node = path[part];
                    if (node.size() != 15 || !node.starts_with(L"VirtualActor_0") ||
                        node.back() < L'0' || node.back() > L'2') continue;
                    const auto anchor = ParseFocusAnchor(path[part + 1]);
                    if (anchor == FocusAnchor::Stage) continue;
                    virtualActorFocus = true;
                    focusSlot = node.back() - L'0';
                    focusAnchor = anchor;
                    relativeFocus = part + 2 < path.size();
                    const std::vector<std::wstring> prefix(path.begin(), path.begin() + part + 2);
                    auto* anchorTarget = findPath(prefix);
                    if (!anchorTarget && !relativeFocus && focusHandle) anchorTarget = il.gcTarget(focusHandle);
                    if (relativeFocus && anchorTarget) focusReference = il.gcNew(anchorTarget, false);
                    if (anchor == FocusAnchor::Head && anchorTarget && getConstraint && getConstraintOffset &&
                        getConstraintActive && getConstraintEnabled && getConstraintAxis && getConstraintWeight) {
                        auto* owner = il.Invoke(il.mComponentGetGo, anchorTarget);
                        void* args[]{constraintType};
                        auto* constraint = owner ? il.Invoke(getConstraint, owner, args) : nullptr;
                        if (constraint && il.ReadBool(getConstraintEnabled, constraint) &&
                            il.ReadBool(getConstraintActive, constraint)) {
                            const auto offset = il.ReadValue<Vec>(getConstraintOffset, constraint, {NAN,NAN,NAN});
                            const int axes = il.ReadValue<int>(getConstraintAxis, constraint, 0);
                            const float weight = il.ReadValue<float>(getConstraintWeight, constraint, 0.f);
                            if (FiniteFocusPoint(offset) && std::isfinite(weight)) {
                                for (size_t axis = 0; axis < offset.size(); ++axis)
                                    if (axes & (1 << axis)) actorFocusWorldOffset[axis] = offset[axis] * weight;
                            }
                        }
                    }
                    break;
                }
                if (focusSlot < 0 && focusHandle) {
                    const auto marker = join(path);
                    for (const auto& binding : authoredActorFocus) {
                        if (binding.stage != stage || binding.marker != marker) continue;
                        const std::wstring anchor(binding.anchor.begin(), binding.anchor.end());
                        focusSlot = binding.slot;
                        focusAnchor = ParseFocusAnchor(anchor);
                        relativeFocus = true;
                        const auto parent = std::find_if(sourceTargets.begin(), sourceTargets.end(),
                            [&](const auto& entry) { return join(entry.first) == binding.ancestor; });
                        if (parent != sourceTargets.end() && parent->second)
                            focusReference = il.gcNew(parent->second, false);
                        break;
                    }
                }
                // An active stage marker may depend on a disabled VirtualActor.
                // Follow the closest constraint, including one on an animated child's parent.
                if (!virtualActorFocus && focusHandle && getConstraint && cameraGetParent &&
                    focusObjectActive && focusApi.active && focusApi.enabled && focusApi.axes &&
                    focusApi.weight && focusApi.offset) {
                    auto* marker = il.gcTarget(focusHandle);
                    auto* node = marker;
                    for (size_t depth = 0; node && depth < path.size(); ++depth) {
                        auto* go = il.Invoke(il.mComponentGetGo, node);
                        void* args[]{constraintType};
                        auto* c = go ? il.Invoke(getConstraint, go, args) : nullptr;
                        if (!c) { node = il.Invoke(cameraGetParent, node); continue; }
                        const auto source = SingleFocusSource(il, c);
                        if (!source.transform) break;
                        auto* parent = il.Invoke(cameraGetParent, source.transform);
                        if (!parent) break;
                        const auto root = Name(il, il.Invoke(il.mComponentGetGo, parent));
                        const auto anchor = ParseFocusAnchor(Name(il, il.Invoke(il.mComponentGetGo, source.transform)));
                        if (anchor == FocusAnchor::Stage || root.size() != 15 || !root.starts_with(L"VirtualActor_0") ||
                            root.back() < L'0' || root.back() > L'2') break;
                        focusConstraint = il.gcNew(c, false);
                        if (!focusConstraint) break;
                        focusConstraintSource = il.gcNew(source.transform, false);
                        if (!focusConstraintSource) { Release(il, focusConstraint); break; }
                        Release(il, focusReference);
                        focusSlot = root.back() - L'0';
                        focusAnchor = anchor;
                        relativeFocus = node != marker;
                        if (relativeFocus) focusReference = il.gcNew(node, false);
                        break;
                    }
                }
                portraitMarker = focusSlot < 0 && StagePortraitMarkerPath(path);
            }
            // Keep the original stage marker as the fallback for an empty cast.
            if (endlessDancePlacement && row.StringPath("name", "") == "mot_live_all-014_in_c_052") {
                focusSlot = 0;
                focusAnchor = FocusAnchor::Eyes;
                focusOffset = 0.f;
            }
            shots.push_back({start, end, fov, focalLength, handle,
                             lens != lenses.end() ? il.gcNew(lens->second, false) : nullptr,
                             focusHandle, focusOffset, focusSlot, focusAnchor, focusReference,
                             relativeFocus, portraitMarker, virtualActorFocus});
            shots.back().actorFocusWorldOffset = actorFocusWorldOffset;
            shots.back().focusConstraint = focusConstraint;
            shots.back().focusConstraintSource = focusConstraintSource;
            if (const auto* optics = row.Find("optics"); optics && optics->IsObject()) {
                auto& shot = shots.back();
                shot.focalClipIn = optics->FloatPath("clipIn", 0.f);
                shot.focalSpeed = optics->FloatPath("speed", 1.f);
                if (shot.focalClipIn >= 0. && shot.focalSpeed > 0.) {
                    shot.focalCurve.Load(optics->Find("focal"));
                    const auto* pose = optics->Find("localPose");
                    if (pose && pose->IsArray() && pose->Size() == shot.poseCurves.size()) {
                        for (size_t i = 0; i < shot.poseCurves.size(); ++i)
                            if (!shot.poseCurves[i].Load(pose->At(i))) { shot.poseCurves = {}; break; }
                    }
                }
            }
        }
        cameraBound = shots.size() == manifest->Size() && il.InvokeSetter(rebuild, il.gcTarget(cameraDirector), nullptr);
    }

    void RefreshActors(UnityIl2CppBridge& il, const StagePhotographyInput& input) {
        if (!input.photography || !input.ownerScene) {
            TickActorVisibility(il, false);
            CancelPhotographyPreparation(il);
            ConfigureActors(il, {});
            for (auto& lease : placementLeases) ReleasePlacement(il, lease);
            ClearActors(il);
            discoveredScene = 0;
            return;
        }
        if (input.session != actorSession || input.ownerScene != discoveredScene) {
            TickActorVisibility(il, false);
            CancelPhotographyPreparation(il);
            ConfigureActors(il, {});
            for (auto& lease : placementLeases) ReleasePlacement(il, lease);
            actorSession = input.session;
            discoveredScene = input.ownerScene;
            probeTicks = 0;
        }
        if (probeTicks && --probeTicks) return;
        probeTicks = 30;
        refreshVirtualCast=true;
        ClearActors(il);
        auto* klass = il.FindClass("Campus.Common", "CampusActorAnimation");
        auto* playerClass = il.FindClass("VL.Animation", "MotionDefinePlayer");
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        if (!klass || !playerClass || !module) return;
        auto fieldOf = reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(module,"il2cpp_class_get_field_from_name"));
        auto read = reinterpret_cast<void(*)(void*,void*,void*)>(GetProcAddress(module,"il2cpp_field_get_value"));
        auto getClass = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_object_get_class"));
        auto assignable = reinterpret_cast<bool(*)(void*,void*)>(GetProcAddress(module,"il2cpp_class_is_assignable_from"));
        auto fieldType = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_field_get_type"));
        auto typeCode = reinterpret_cast<int(*)(void*)>(GetProcAddress(module,"il2cpp_type_get_type"));
        auto* object = il.FindClass("UnityEngine", "Object");
        if (!fieldOf || !read || !getClass || !assignable || !fieldType || !typeCode || !object) return;
        auto* field = fieldOf(klass, "_animationPlayer");
        auto* instanceId = il.classGetMethod(object, "GetInstanceID", 0);
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* parent = transform ? il.classGetMethod(transform, "get_parent", 0) : nullptr;
        if (!field || !instanceId || !parent) return;
        auto* type = fieldType(field);
        if (!type || (typeCode(type) != 0x12 && typeCode(type) != 0x1c)) return;
        auto* goClass = il.FindClass("UnityEngine", "GameObject");
        auto* getComponent = goClass ? il.FindMethodWithParams(goClass, "GetComponent", 1, "System.Type") : nullptr;
        auto* findTransforms = actorLightMovementSlots && goClass
            ? il.FindMethodWithParams(goClass, "GetComponentsInChildren", 2, "System.Type", "Boolean") : nullptr;
        auto* transformType = findTransforms ? il.typeGetObject(il.classGetType(transform)) : nullptr;
        auto* animatorClass = il.FindClass("UnityEngine", "Animator");
        auto* animatorType = animatorClass ? il.typeGetObject(il.classGetType(animatorClass)) : nullptr;
        auto* getAnimator = il.FindMethodWithParams(goClass, "GetComponentInChildren", 1, "System.Type");
        auto* getBone = il.FindMethodWithParams(animatorClass, "GetBoneTransform", 1, "HumanBodyBones");
        auto* isHuman = animatorClass ? il.classGetMethod(animatorClass, "get_isHuman", 0) : nullptr;
        auto* getHumanScale = animatorClass ? il.classGetMethod(animatorClass, "get_humanScale", 0) : nullptr;
        auto* controllerClass = il.FindClass("Campus.Common", "CampusActorController");
        auto* actorClass = controllerClass ? controllerClass : input.primaryActor ? getClass(input.primaryActor) : nullptr;
        auto* actorType = actorClass ? il.typeGetObject(il.classGetType(actorClass)) : nullptr;
        auto* getDescriptor = controllerClass ? il.classGetMethod(controllerClass, "get_descriptor", 0) : nullptr;
        getActorEffector = controllerClass ? il.classGetMethod(controllerClass, "GetCurrentCustomLookAtEffector", 0) : nullptr;
        getEyeCorrection = controllerClass ? il.classGetMethod(controllerClass, "get_LookAtEyeSideCorrectionWeight", 0) : nullptr;
        setEyeCorrection = controllerClass ? il.FindMethodWithParams(controllerClass, "set_LookAtEyeSideCorrectionWeight", 1, "Single") : nullptr;
        getAnimationEffector = il.classGetMethod(klass, "get_CustomLookAtEffector", 0);
        sceneBehaviour = il.FindClass("UnityEngine", "Behaviour");
        sceneEnabled = sceneBehaviour ? il.classGetMethod(sceneBehaviour, "get_enabled", 0) : nullptr;
        setSceneEnabled = sceneBehaviour ? il.classGetMethod(sceneBehaviour, "set_enabled", 1) : nullptr;
        photoLookAtType = il.FindClass("Campus.Photography", "PhotographyActorLookAtController");
        faceCorrectionType = il.FindClass("Campus.Common", "CampusActorFaceCorrection");
        faceCorrectionField = controllerClass ? fieldOf(controllerClass, "_faceCorrection") : nullptr;
        auto* correctionType = faceCorrectionField ? fieldType(faceCorrectionField) : nullptr;
        if (!correctionType || typeCode(correctionType) != 0x12) faceCorrectionField = nullptr;
        lookAtControllerType = il.FindClass("Campus.Common.LookAt", "CampusActorLookAtController");
        lookAtActor = lookAtControllerType ? il.classGetMethod(lookAtControllerType, "get_Actor", 0) : nullptr;
        getDisableLookAtAuto = lookAtControllerType ? il.classGetMethod(lookAtControllerType, "get_IsDisableAutoUpdate", 0) : nullptr;
        setDisableLookAtAuto = il.FindMethodWithParams(lookAtControllerType, "set_IsDisableAutoUpdate", 1, "Boolean");
        // Use the inherited float only when the current game exposes that exact field contract.
        actorObjectClass = getClass;
        actorClassAssignable = assignable;
        actorEyeEffectorClass = il.FindClass("VL.IK", "CustomLookAtEffector");
        auto* weightField = actorEyeEffectorClass ? fieldOf(actorEyeEffectorClass, "eyesWeight") : nullptr;
        auto* weightType = weightField ? fieldType(weightField) : nullptr;
        if (!readField) readField = read;
        if (!writeField) writeField = reinterpret_cast<void(*)(void*,void*,void*)>(GetProcAddress(module,"il2cpp_field_set_value"));
        actorEyeWeight = weightType && typeCode(weightType) == 0x0c && readField && writeField ? weightField : nullptr;
        photographyGazeClass = il.FindClass("Campus.Common", "CampusCustomLookAtEffector");
        auto* gazeField = photographyGazeClass ? fieldOf(photographyGazeClass, "isEnableLookAt") : nullptr;
        auto* gazeType = gazeField ? fieldType(gazeField) : nullptr;
        photographyGazeEnabledField = gazeType && typeCode(gazeType) == 0x02 && readField && writeField ? gazeField : nullptr;
        Visit(il, klass, input.ownerScene, [&](void* animation, void* go) {
            void* player = nullptr;
            read(animation, field, &player);
            if (!player || !assignable(playerClass, getClass(player))) return;
            const int id = il.ReadValue<int>(instanceId, animation);
            if (!id || std::any_of(actors.begin(), actors.end(), [&](const Actor& a) { return a.id == id; })) return;
            auto label = Name(il, go);
            void* root = nullptr;
            void* controller = nullptr;
            for (void* t = il.Invoke(getTransform, go); t; t = il.Invoke(parent, t)) {
                auto* owner = il.Invoke(il.mComponentGetGo, t);
                if (!owner || il.ReadSceneHandle(owner) != input.ownerScene) break;
                void* args[]{actorType};
                if (!root && getComponent && actorType) {
                    controller = il.Invoke(getComponent, owner, args);
                    if (controller) root = t;
                }
                const auto current = Name(il, owner);
                if (!current.empty() && (current.find(L"GakuActors[") != std::wstring::npos ||
                    (label.find(L"GakuActors[") == std::wstring::npos && current.starts_with(L"chr_")))) label = current;
            }
            if (auto* handle = il.gcNew(player, false)) {
                auto* descriptor = controller && getDescriptor ? il.Invoke(getDescriptor, controller) : nullptr;
                auto* descriptorClass = descriptor ? getClass(descriptor) : nullptr;
                auto* getBody = descriptorClass ? il.classGetMethod(descriptorClass, "get_body", 0) : nullptr;
                const auto body = getBody ? LiveBundleMountRunner::ReadString(il.Invoke(getBody, descriptor)) : std::wstring{};
                std::string character;
                if (body.starts_with(L"mdl_chr_") && body.size() > 12 && body[12] == L'-' &&
                    std::all_of(body.begin() + 8, body.begin() + 12, [](wchar_t c) { return c >= L'a' && c <= L'z'; })) {
                    for (size_t letter = 8; letter < 12; ++letter) character.push_back(static_cast<char>(body[letter]));
                }
                void* headHandle = nullptr;
                void* rightHand = nullptr;
                void* leftHand = nullptr;
                float humanScale = 0.f;
                void* seatPelvis = nullptr;
                unsigned eyeBoneMask = 0;
                std::array<void*, 2> eyes{};
                // The Stage selection ID belongs to CampusActorAnimation.
                // Actors instead owns the corresponding CampusActorController.
                const int controllerId = controller ? il.ReadValue<int>(instanceId, controller) : 0;
                const float modelScaleBase = ScanExternalBaseScale(controllerId);
                if (root && animatorType && getAnimator && getBone && isHuman) {
                    auto* owner = il.Invoke(il.mComponentGetGo, root);
                    void* animatorArgs[]{animatorType};
                    if (auto* animator = owner ? il.Invoke(getAnimator, owner, animatorArgs) : nullptr;
                        animator && il.ReadBool(isHuman, animator)) {
                        humanScale = il.ReadValue<float>(getHumanScale, animator);
                        if (endlessDancePlacement || actorProportion.Ready() || modelScaleBase > 0.f) {
                            int hips = 0; // UnityEngine.HumanBodyBones.Hips
                            void* hipsArgs[]{&hips};
                            if (auto* bone = il.Invoke(getBone, animator, hipsArgs)) seatPelvis = il.gcNew(bone, false);
                        }
                        int head = 10; // UnityEngine.HumanBodyBones.Head
                        void* boneArgs[]{&head};
                        if (auto* bone = il.Invoke(getBone, animator, boneArgs)) headHandle = il.gcNew(bone, false);
                        int hand = 18; // UnityEngine.HumanBodyBones.RightHand
                        void* handArgs[]{&hand};
                        if (auto* bone = il.Invoke(getBone, animator, handArgs)) rightHand = il.gcNew(bone, false);
                        hand = 17; // UnityEngine.HumanBodyBones.LeftHand
                        if (auto* bone = il.Invoke(getBone, animator, handArgs)) leftHand = il.gcNew(bone, false);
                        int leftEye = 21, rightEye = 22; // UnityEngine.HumanBodyBones
                        void* leftArgs[]{&leftEye};
                        void* rightArgs[]{&rightEye};
                        if (auto* eye = il.Invoke(getBone, animator, leftArgs)) {
                            eyeBoneMask |= 1u;
                            eyes[0] = il.gcNew(eye, false);
                        }
                        if (auto* eye = il.Invoke(getBone, animator, rightArgs)) {
                            eyeBoneMask |= 2u;
                            eyes[1] = il.gcNew(eye, false);
                        }
                    }
                }
                auto* getUniqueId = descriptorClass ? il.classGetMethod(descriptorClass, "get_uniqueId", 0) : nullptr;
                const bool actorsAdded = getUniqueId &&
                    LiveBundleMountRunner::ReadString(il.Invoke(getUniqueId, descriptor)).starts_with(L"gakuactors-");
                void* movementRoot = nullptr;
                if (root && transformType) {
                    auto* owner = il.Invoke(il.mComponentGetGo, root);
                    bool includeInactive = true;
                    void* args[]{transformType, &includeInactive};
                    auto* nodes = owner ? il.Invoke(findTransforms, owner, args) : nullptr;
                    auto* pin = nodes ? il.gcNew(nodes, true) : nullptr;
                    if (pin) {
                        auto** items = reinterpret_cast<void**>(static_cast<char*>(nodes) + 32);
                        auto* found = UniqueActorMovementRoot(items, il.arrayLength(nodes),
                            [&](void* node, std::wstring_view expected) {
                                // Object.name on a Transform is its GameObject name.
                                return LiveBundleMountRunner::StringEquals(il.Invoke(il.mObjectGetName, node), expected);
                            },
                            [&](void* node) { return il.Invoke(parent, node); });
                        if (found) movementRoot = il.gcNew(found, false);
                        il.gcFree(pin);
                    }
                }
                actors.push_back({id, std::move(label), handle, root ? il.gcNew(root, false) : nullptr, headHandle,
                                  controller ? il.gcNew(controller, false) : nullptr, il.gcNew(animation, false), actorsAdded, eyeBoneMask, eyes, rightHand, leftHand, humanScale, seatPelvis, std::move(character), movementRoot, controllerId, modelScaleBase});
            }
        });
        std::sort(actors.begin(), actors.end(), [](const Actor& a, const Actor& b) { return a.id < b.id; });
    }

    void LoadVenueMarks(const GakuMotion::jsonlite::Value& profile) {
        layout.Load(profile.Find("actorLayout"));
    }

    bool VenueMarksReady() const { return PlacementReady() && layout.Has(0); }

    void TickVenueMarks(UnityIl2CppBridge& il, const StagePhotographyInput& input,
                        const std::array<int, nativeActorSlots>& selected, const Vec& alignment) {
        if (!VenueMarksReady()) return;
        RefreshActors(il, input);
        if (!input.photography || !PrepareActorVisibility(il, selected)) return;
        std::array<PerformerPlacement, nativeActorSlots> marks{};
        ApplyPlacement(il, selected, 0., marks, alignment, false, false);
    }

    void ConfigureSwing(const StagePhysics& config){liveWind.settings=config;}
    // Only ControlEngineCast publishes SyncJobs. Photography steps its own graph.
    bool NeedsSwingFallback() const { return engineLive && ActorSlotReady(0) && !SwingReady(); }
    bool SwingReady()const{return liveWind.physics.stats.available && liveWind.physics.responding;}
    std::string SwingStatus()const{return liveWind.physics.Status();}
    bool ActorWindReady(size_t slot) const {
        return slot<liveWind.actorWind.follow.size() && ActorSlotReady(slot) && !liveWind.sources.empty() && (!engineLive || liveWind.nativeSetter);
    }
    bool ActorWindEnabled(size_t slot) const {
        return slot>=liveWind.actorWind.follow.size() || liveWind.actorWind.follow[slot];
    }
    bool SetActorWind(size_t slot,bool enabled){
        if(!ActorWindReady(slot) || ActorWindEnabled(slot)==enabled) return false;
        liveWind.actorWind.follow[slot]=enabled;
        lastActorSample.reset();
        return true;
    }
    void MuteWindForComparison(bool muted){liveWind.muted=muted;lastActorSample.reset();}
    bool EnableWind(bool enabled) {
        if (engineLive) {
            liveWind.enabled = enabled && engineWindSources;
            liveWind.mode = liveWind.enabled ? "native" : "idle";
            return liveWind.enabled;
        }
        liveWind.enabled=enabled && !liveWind.sources.empty();
        return liveWind.enabled;
    }
    void ReleaseActorWriters(UnityIl2CppBridge& il, bool restoreLegs = false) {
        if (restoreLegs) RestoreRailLegs(il);
        CancelPhotographyPreparation(il);
        lastActorSample.reset();
        drivingPlayers=false;
        liveWind.Clear(il);
        swingProbe.Stop(il, "stage_pose_inactive");
        ConfigureActors(il, {});
        if (virtualCast.PendingRelease()) SyncVirtualActors(il,{});
        for (auto& lease : placementLeases) ReleasePlacement(il, lease);
    }

    bool TickActors(UnityIl2CppBridge& il, const StagePhotographyInput& input,
                    const std::array<int, nativeActorSlots>& selected, double seconds, bool motionOwnsPose, bool discontinuity,
                    bool paused, const ActorSlotSwitches& freezeHead, const ActorSlotSwitches& stagePupils,
                    const std::array<PerformerPlacement, nativeActorSlots>& settings, const Vec& alignment,
                    void* windPresentation=nullptr) {
        if (!ActorReady()) return false;
        if (!input.photography || motionOwnsPose || selected != bound) RestoreRailLegs(il);
        RefreshActors(il, input);
        const bool duplicate = std::any_of(selected.begin(), selected.end(), [&](int id) {
            return id != 0 && std::count(selected.begin(), selected.end(), id) > 1;
        });
        const bool photoChange = !engineLive && !motionOwnsPose && selected != bound;
        if (photoChange && GetTickCount64() >= nextWakeTrace && preparingCast == std::array<int,nativeActorSlots>{} && !duplicate) {
            for (size_t i=0; i<selected.size(); ++i) if (selected[i] && selected[i]!=bound[i]) {
                const auto a = std::find_if(actors.begin(),actors.end(),[&](const Actor& v){return v.id==selected[i];});
                CastEvent("request",i,selected[i]," previous=" + std::to_string(bound[i]) +
                    " time=" + std::to_string(seconds) + " paused=" + std::to_string(paused) +
                    " slotReady=" + std::to_string(ActorSlotReady(i)) +
                    (a==actors.end() ? std::string(" found=0") : " found=1 character=" + a->character +
                        " added=" + std::to_string(a->actorsAdded) + " controller=" + std::to_string(a->controllerId) +
                        StagePhotographyPlayback::DescribeGraph(il,a->player ? il.gcTarget(a->player) : nullptr)));
            }
        }
        if (!input.photography || motionOwnsPose || duplicate) {
            if (duplicate && !motionOwnsPose) CastEvent("duplicate",0,selected[0]);
            ReleaseActorWriters(il);
            return std::all_of(selected.begin(), selected.end(), [](int id) { return id == 0; });
        }
        // Retry a failed clock restore without discarding the user's pending selection.
        if (!PrepareActorVisibility(il, selected)) {
            if (!engineLive && GetTickCount64() >= nextWakeTrace) {
                CastEvent("wake_pending",0,selected[0]," sleeping=" + std::to_string(sleepingActors.size()));
                nextWakeTrace = GetTickCount64() + 2000;
            }
            return true;
        }
        nextWakeTrace = 0;
        if (engineLive) {
            // Submit volume inputs to the bound cast. Never run the manual
            // graph, clock, placement or bone simulation paths below.
            drivingPlayers = false;
            const bool configured = ConfigureActors(il, selected);
            if (configured && ControlEngineCast(il, {seconds, settings, alignment, stagePupils, freezeHead}, paused, discontinuity))
                return true;
            if (actorReturnLog.write) actorReturnLog.write(actorReturnLog.context,GAKU_LOG_WARNING,
                configured ? "[GakuStage] ControlEngineCast failed" : "[GakuStage] ConfigureActors failed");
            ConfigureActors(il, {});
            return false;
        }
        std::array<int, nativeActorSlots> incoming{};
        for (size_t slot = 0; slot < selected.size(); ++slot) {
            if (!selected[slot] || std::find(bound.begin(), bound.end(), selected[slot]) != bound.end()) continue;
            const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                return value.id == selected[slot] && value.actorsAdded;
            });
            if (actor != actors.end()) incoming[slot] = actor->id;
        }
        const auto preparation = PreparePhotographyPlacement(il, incoming, seconds, settings, alignment);
        if (preparation == PhotographyPreparation::Waiting) return true;
        if (preparation == PhotographyPreparation::Failed) {
            CancelPhotographyPreparation(il);
            return false;
        }

        const auto comparisonActor = std::find_if(actors.begin(), actors.end(), [&](const Actor& actor) {
            return actor.id == initialResetComparison.actor;
        });
        const bool comparisonFrame = paused && seconds == 0.0 && !initialResetComparison.complete &&
            comparisonActor != actors.end() && std::find(selected.begin(), selected.end(), comparisonActor->id) != selected.end() &&
            std::find(bound.begin(), bound.end(), comparisonActor->id) == bound.end();
        const auto snapshotComparisonActor = [&] {
            const auto& actor = *comparisonActor;
            return ReadStageActorParameters(il, actor.controller ? il.gcTarget(actor.controller) : nullptr,
                actor.animation ? il.gcTarget(actor.animation) : nullptr, actor.root ? il.gcTarget(actor.root) : nullptr);
        };
        if (comparisonFrame) initialResetComparison.beforeBinding = snapshotComparisonActor();
        const int traceActor = firstEvaluation.PendingActor();
        const auto traceSlot = std::find(selected.begin(), selected.end(), traceActor);
        const bool traceFirst = traceActor && paused && seconds <= 0.001001 && traceSlot != selected.end() &&
            (discontinuity || std::find(bound.begin(), bound.end(), traceActor) == bound.end());
        void* traceRoot{};
        if (traceFirst) {
            const auto actor = std::find_if(actors.begin(), actors.end(), [traceActor](const Actor& value) {
                return value.id == traceActor;
            });
            traceRoot = actor != actors.end() && actor->root ? il.gcTarget(actor->root) : nullptr;
            firstEvaluation.Prepare(il, traceRoot);
        }
        const auto previousCast = bound;
        if (ConfigureActors(il, selected)) {
            if (comparisonFrame) initialResetComparison.afterBinding = snapshotComparisonActor();
            drivingPlayers=usePlayerClock && ActorsActive() && !comparisonFrame;
            photographyPlayback.HoldGraphs(il,paused && ActorsActive(),drivingPlayers);
            const PausedActorSample sample{seconds, settings, alignment, stagePupils, freezeHead};
            // Re-evaluating a held time can overwrite the newly placed actor's
            // dynamic-bone pose immediately after its one-shot reset.
            if(paused || !drivingPlayers || !liveWind.enabled) liveWind.Clear(il);
            const bool keepSample = (paused || drivingPlayers) && ActorsActive() && !comparisonFrame && !traceFirst &&
                StageActorRuntime::Hold(discontinuity,lastActorSample == sample);
            if(keepSample) ++heldSamples;
            if (!keepSample) lastActorSample.reset();
            if (keepSample) swingTime.Delta(seconds, true, false);
            // Pausing skips sampling, never the scene handoff. Do not advance the
            // actor graph or reset physics when a photo controller is re-enabled.
            PrepareActorRigs(il, bound, stagePupils);
            const auto sampleStart = keepSample ? std::chrono::steady_clock::time_point{} : std::chrono::steady_clock::now();
            if (!keepSample && ActorsActive()) UpdateLiveFaces(il, seconds);
            for (size_t slot = 0; slot < bound.size(); ++slot) {
                auto& driver = faceCorrections[slot];
                if (!bound[slot]) {
                    driver.Release(il, objectAlive, sceneEnabled, setSceneEnabled);
                    continue;
                }
                const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                    return value.id == bound[slot];
                });
                auto* controller = actor != actors.end() && actor->controller ? il.gcTarget(actor->controller) : nullptr;
                const auto& live = liveFaces[slot];
                if (!keepSample && actor != actors.end() && actor->root) {
                    stageFace.Prepare(il, headHold, slot, actor->id, il.gcTarget(actor->root), controller,
                        [&](int channel) {
                            // ApplyLiveFaces already protects explicitly sampled channels.
                            return live.actor == actor->id &&
                                std::ranges::binary_search(live.weights, channel, {}, &LiveFace::Weight::index);
                        });
                }
                const bool ownsFace = stageFace.OwnsEyes(slot, bound[slot]) || (paused && freezeHead[slot]) ||
                    (live.actor == bound[slot] && !live.weights.empty());
                if (!ownsFace || !faceCorrectionField || !readField) {
                    driver.Release(il, objectAlive, sceneEnabled, setSceneEnabled);
                    continue;
                }
                void* correction = nullptr;
                if (ActorObjectAlive(il, controller))
                    readField(controller, faceCorrectionField, &correction);
                HoldSceneDriver(il, driver, correction, faceCorrectionType);
            }
            bool sampled = keepSample;
            if (!keepSample) {
                RestoreRailLegs(il);
                // Acquire the original transform before the first evaluation can write a pose.
                const bool selecting = std::any_of(selected.begin(), selected.end(), [&](int id) {
                    return id && std::none_of(placementLeases.begin(), placementLeases.end(),
                        [&](const PlacementLease& lease) { return lease.id == id; });
                });
                // Prepare the native evaluation pose before applying the final stage mark.
                ApplyPlacement(il, selected, seconds, settings, alignment, true, selecting || discontinuity);
                const bool placementJump = std::any_of(placementLeases.begin(), placementLeases.end(),
                    [&](const PlacementLease& lease) {
                        auto* root = lease.root && lease.hasLastPosition ? il.gcTarget(lease.root) : nullptr;
                        if (!root) return false;
                        const auto pos = il.ReadValue<Vec>(getPosition, root, {NAN, NAN, NAN});
                        const float dx = pos[0] - lease.lastPhysicsPosition[0];
                        const float dy = pos[1] - lease.lastPhysicsPosition[1];
                        const float dz = pos[2] - lease.lastPhysicsPosition[2];
                        return dx*dx + dy*dy + dz*dz > 2.25f;
                    });
                stageFace.Apply(il, headHold);
                void* sampledRoot{};
                if (swingProbe.Active()) {
                    const int id = swingProbe.Actor();
                    const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                        return value.id == id && std::find(bound.begin(), bound.end(), id) != bound.end();
                    });
                    auto* controller = actor != actors.end() && actor->controller ? il.gcTarget(actor->controller) : nullptr;
                    sampledRoot = actor != actors.end() && actor->root ? il.gcTarget(actor->root) : nullptr;
                    swingProbe.BeforeEvaluate(il, controller, sampledRoot, seconds, discontinuity);
                }
                void* probeRoot = nullptr;
                const auto probeSlot = static_cast<size_t>(std::find(bound.begin(), bound.end(), faceProbe.actor) - bound.begin());
                if (faceProbe.framesLeft && probeSlot < bound.size() && !(paused && freezeHead[probeSlot])) {
                    const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                        return value.id == faceProbe.actor && std::find(bound.begin(), bound.end(), value.id) != bound.end();
                    });
                    if (actor != actors.end() && actor->root) probeRoot = il.gcTarget(actor->root);
                    if (probeRoot) faceProbe.before = headHold.ReadFaceWeights(il, probeRoot);
                }
                const float swingDelta = swingTime.Delta(seconds, paused, discontinuity);
                const bool newCast = bound != previousCast &&
                    std::any_of(bound.begin(), bound.end(), [&](int id) {
                        return id && std::find(previousCast.begin(), previousCast.end(), id) == previousCast.end();
                    });
                bool resetBeforeStep=false;
                auto resetPlayers=[&](){
                    for(size_t i=0;i<bound.size();++i)
                        if(bound[i]) actorPhysicsHandoffs[i]=PhysicsHandoff::Pending;
                    auto before=actorRuntime.resets;
                    InitializeBoundActorPhysics(il,false);
                    seekResets+=actorRuntime.resets-before;
                    resetBeforeStep=actorRuntime.resets>before;
                    if(resetBeforeStep) swingOriginStatus="native_reset_before_player_step";
                };
                // Replay the approach to a seek, not 16 copies of the end pose.
                // Advance every bound actor before changing the shared wind.
                bool replayed=false;
                auto evaluateWindPose=[&](double t,float elapsed){
                    liveWind.Apply(il,actors,bound);
                    photographyPlayback.PrepareDirector(il,liveWind,bound,[&](size_t slot){
                        if(slot>=tracks.size() || !tracks[slot] || !bound[slot]) return false;
                        for(const auto& actor:actors) if(actor.id==bound[slot] && actor.player)
                            return directorTracks[slot].Active(il,il.gcTarget(actorDirector),
                                il.gcTarget(tracks[slot]),il.gcTarget(actor.player),t);
                        return false;
                    });
                    // Only use unmodified wind frequencies when all bound jobs can advance together.
                    liveWind.timedDirector=elapsed>0 && elapsed<=.05f && t>=elapsed;
                    for(size_t i=0;i<bound.size();++i)
                        if(bound[i] && !(liveWind.verifiedEnd[i]>0)) liveWind.timedDirector=false;
                    return liveWind.actorWind.Director(il,liveWind,photographyPlayback,bound,t,[&](){
                        auto* director=il.gcTarget(actorDirector);
                        if(director && liveWind.timedDirector){
                            void* args[]{&t};
                            if(!il.InvokeSetter(setTime,director,args)) return false;
                            if(auto result=photographyPlayback.StepActorDirector(il,director,bound,elapsed,t,liveWind))
                                return *result;
                            // No timed solve took place. Let SamplePlayers advance manually.
                            return il.InvokeSetter(evaluate,director,nullptr);
                        }
                        return EvaluateStageActors(il,director,t,false);
                    });
                };
                const bool actorClock=drivingPlayers && liveWind.clockOffset>=0 &&
                    std::any_of(directorTracks.begin(),directorTracks.end(),[](const auto& x){return x.binding && x.muted;});
                if(actorClock && discontinuity && (!liveWind.enabled || windPresentation) &&
                   !comparisonFrame && !traceFirst && !newCast && !placementJump &&
                   seconds>=(StageActorRuntime::settleSteps-1)*double(StageActorRuntime::fixedStep)){
                    replayed=true;
                    for(int i=0;i<StageActorRuntime::settleSteps-1;++i){
                        const double t=external::StageWindClock::StepTime(seconds,StageActorRuntime::settleSteps-1-i,StageActorRuntime::fixedStep);
                        ApplyPlacement(il,selected,t,settings,alignment,true,true);
                        if((liveWind.enabled && !Evaluate(il,windPresentation,t)) || !evaluateWindPose(t,i?StageActorRuntime::fixedStep:0.f)){
                            replayed=false;
                            break;
                        }
                        if(!i) resetPlayers();
                        photographyPlayback.SamplePlayers(il,true,true,0,getPosition,liveWind,bound,t,i,true);
                    }
                    ApplyPlacement(il,selected,seconds,settings,alignment,true,true);
                    if(liveWind.enabled && !Evaluate(il,windPresentation,seconds)) {
                        CastEvent("wind_failed",0,selected[0]);
                        return false;
                    }
                }
                if(comparisonFrame) initialResetComparison.beforeTimeline=snapshotComparisonActor();
                const bool windPose=actorClock && !traceFirst && !comparisonFrame &&
                    (replayed || (swingDelta>0 && !discontinuity && !placementJump && !newCast));
                if(!ActorsActive() || (windPose ? evaluateWindPose(seconds,replayed?StageActorRuntime::fixedStep:swingDelta) :
                   EvaluateStageActors(il,il.gcTarget(actorDirector),seconds,traceFirst))){
                    swingProbe.AfterTimeline(il,sampledRoot,swingDelta);
                    if(ActorsActive() && !comparisonFrame){
                        const bool jump=discontinuity || placementJump || newCast;
                        if(drivingPlayers && jump && !replayed) resetPlayers();
                        if(!windPose && drivingPlayers && (!paused || jump)) liveWind.Apply(il,actors,bound);
                        photographyPlayback.SamplePlayers(il,drivingPlayers,jump,swingDelta,getPosition,liveWind,bound,seconds,
                            replayed ? StageActorRuntime::settleSteps-1 : -1,windPose);
                        if(paused) liveWind.Clear(il);
                    }
                    if (comparisonFrame) initialResetComparison.afterTimeline = snapshotComparisonActor();
                    ApplyLiveFaces(il);
                    stageFace.Capture(il, headHold, seconds);
                    if (probeRoot) {
                        --faceProbe.framesLeft;
                        faceProbe.after = headHold.ReadFaceWeights(il, probeRoot);
                        faceProbe.frame = il.ReadValue<int>(faceProbeFrame, nullptr, -1);
                        const auto delta = FaceProbeDelta(faceProbe.before, faceProbe.after);
                        if (delta >= 0.f) {
                            ++faceProbe.timelineSamples;
                            faceProbe.evaluatedChanges += delta > 0.01f;
                            faceProbe.evaluationDelta = std::max(faceProbe.evaluationDelta, delta);
                        }
                    }
                    ApplyPlacement(il, selected, seconds, settings, alignment, false, selecting || discontinuity,
                        nullptr, resetBeforeStep);
                    ApplyRailLegs(il, bound[0], seconds, alignment);
                    swingProbe.BeforeReset(il);
                    if (comparisonFrame) initialResetComparison.beforeReset = snapshotComparisonActor();
                    if (!paused || seconds != 0.0)
                        for (auto& handoff : actorPhysicsHandoffs)
                            if (handoff == PhysicsHandoff::SkippedForComparison) handoff = PhysicsHandoff::Pending;
                    if (ActorsActive() && !resetBeforeStep) {
                        // The final placed pose also covers players without a controllable graph.
                        const bool jump=!comparisonFrame && (discontinuity || placementJump || newCast);
                        if(jump) for(size_t i=0;i<bound.size();++i)
                            if(bound[i] && (discontinuity || placementJump || previousCast[i]!=bound[i]))
                                actorPhysicsHandoffs[i]=PhysicsHandoff::Pending;
                        auto before=actorRuntime.resets;
                        InitializeBoundActorPhysics(il, comparisonFrame);
                        if(jump && actorRuntime.resets>before){
                            swingOriginStatus="native_reset_after_placement";
                            seekResets+=actorRuntime.resets-before;
                        }
                    }
                    if (comparisonFrame) {
                        initialResetComparison.afterReset = snapshotComparisonActor();
                        initialResetComparison.complete = true;
                    }
                    swingProbe.AfterEvaluate(il, sampledRoot);
                    if(ActorsActive()){
                        ++poseSamples;
                        sampleNs+=std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now()-sampleStart).count();
                        lastActorSample=sample;
                        for(const auto& a:actors)
                            if(a.controller && std::find(bound.begin(),bound.end(),a.id)!=bound.end())
                                actorRuntime.RefreshAO(il,il.gcTarget(a.controller));
                    }
                    sampled = true;
                }
            }
            if (sampled) {
                const bool active = ActorsActive();
                for (size_t slot = 0; slot < selected.size(); ++slot) {
                    const auto actor = std::find_if(actors.begin(), actors.end(), [&](const Actor& value) {
                        return value.id == selected[slot];
                    });
                    const bool hasActor = active && actor != actors.end();
                    if (hasActor && paused && freezeHead[slot]) {
                        headHold.Refresh(il, slot, actor->id, seconds,
                            actor->root ? il.gcTarget(actor->root) : nullptr, actor->head ? il.gcTarget(actor->head) : nullptr);
                    } else headHold.ClearSlot(il, slot);
                    if (hasActor && stagePupils[slot]) {
                        std::array<void*, 2> eyes{};
                        for (size_t index = 0; index < eyes.size(); ++index)
                            if (actor->eyes[index]) eyes[index] = il.gcTarget(actor->eyes[index]);
                        pupilControl.Capture(il, slot, actor->id, seconds, discontinuity, eyes);
                    } else pupilControl.ClearSlot(il, slot);
                }
                headHold.Apply(il);
                pupilControl.ApplyBeforeRender(il);
                if (photoChange && ActorsActive()) CastEvent("evaluated",0,selected[0],
                    " time=" + std::to_string(seconds) + " held=" + std::to_string(keepSample));
                return true;
            }
            CastEvent("evaluation_failed",0,selected[0]," time=" + std::to_string(seconds));
        } else {
            CastEvent("configure_failed",0,selected[0]);
            if (traceFirst) firstEvaluation.BindingFailed(il);
        }
        liveWind.Clear(il);
        swingProbe.Stop(il, "actor_evaluation_failed");
        ConfigureActors(il, {});
        for (auto& lease : placementLeases) ReleasePlacement(il, lease);
        return false;
    }

    bool TickCamera(UnityIl2CppBridge& il, const GakuHostApi& host, bool wanted, bool useLiveZoom, bool useLiveDepth, bool showLetterbox, int ownerScene, double seconds,
                    int hifMotion = -1, const Vec& alignment = {}, bool playing = false, bool seeking = false,
                    RoarTimeline* renderClock = nullptr) {
        if (cutTrace.enabled && playing && !engineCamera.running) {
            cutTrace.budget=160;
            cutTrace.lastShot=-1;
        }
        outputSample.pending=moviePending=false;
        cutClock=engineLive && playing && !seeking ? renderClock : nullptr;
        cutTrace.renderMaster=cutTrace.renderLight=cutTrace.renderActor=-1.;
        cameraFailure = nullptr;
        if (!wanted) { ReleaseCamera(il); return true; }
        if (!CameraReady()) {
            cameraFailure = "预设镜头不可用。";
            ReleaseCamera(il);
            return false;
        }
        auto* camera = stageOutput.Output(il);
        if (!camera) {
            if (!stageOutput.Create(il, il.Invoke(il.mCameraMain, nullptr))) {
                cameraFailure = stageOutput.Failure();
                ReleaseCamera(il);
                return false;
            }
            camera = stageOutput.Output(il);
        }
        auto* go = camera ? il.Invoke(il.mComponentGetGo, camera) : nullptr;
        auto* transform = go ? il.Invoke(getTransform, go) : nullptr;
        if (!camera || !transform || (cameraHandle && camera != il.gcTarget(cameraHandle))) {
            ReleaseCamera(il);
            return false;
        }
        if (cameraHandle && !stageOutput.OriginalSuspended(il)) {
            cameraFailure = "摄影相机已重新启动，舞台已释放独立出画相机。";
            ReleaseCamera(il);
            return false;
        }
        if (!stageOutput.SyncTargets(il)) {
            cameraFailure = "舞台相机无法同步摄影渲染纹理，已交还摄影相机。";
            ReleaseCamera(il);
            return false;
        }
        if (!cameraHandle) {
            cameraHandle = il.gcNew(camera, false);
            cameraTransform = il.gcNew(transform, false);
            if (!cameraHandle || !cameraTransform) {
                cameraFailure = "舞台相机句柄分配失败。";
                ReleaseCamera(il);
                return false;
            }
            host.queryService(host.hostContext, GAKU_SERVICE_LOG, 1, sizeof(cameraLog), &cameraLog);
            cameraWatchdog.Arm(GetTickCount64());
            cameraBridge = &il;
            cameraThread.store(GetCurrentThreadId(), std::memory_order_release);
            lightingProbe.ConnectStageDepth(il, host, camera);
            if(engineLive)lightingProbe.ObserveActorPhysicsVolume([](void* context,const ShotPhysicsSample& shot){
                auto& owner=*static_cast<NativePerformance*>(context);
                if(owner.engineLive && owner.cameraBridge)owner.liveWind.ShotVolume(*owner.cameraBridge,shot);
            },this);
            observingWrites = ConnectCameraRender(il, host) || lightingProbe.ObserveStageVolume(&CameraWritten, this);
            if (!observingWrites) {
                cameraFailure = "无法订阅摄影相机渲染，已交还摄影相机。";
                ReleaseCamera(il);
                return false;
            }
            if (!stageOutput.Show(il)) {
                cameraFailure = "舞台出画相机启动失败，已交还摄影相机。";
                ReleaseCamera(il);
                return false;
            }
            if (auto* brain = stageOutput.Brain(il); brain && cinemachineTrack && !ending.count) {
                int manualUpdate = 3;
                writeField(brain, brainUpdateMode, &manualUpdate);
                bool on = true;
                void* enable[]{&on};
                auto* director = il.gcTarget(cameraDirector);
                void* binding[]{il.gcTarget(cinemachineTrack), brain};
                nativeCameraBinding = il.InvokeSetter(setBinding, director, binding);
                if (nativeCameraBinding && il.InvokeSetter(enableBrain, brain, enable)) {
                    for (const auto& shot : shots)
                        if (shot.lensComponent) il.InvokeSetter(enableBrain, il.gcTarget(shot.lensComponent), enable);
                    if (!engineLive && il.InvokeSetter(rebuild, director, nullptr) &&
                        il.InvokeSetter(playCameraGraph, director, nullptr) && rebindCameraOutputs)
                        il.InvokeSetter(rebindCameraOutputs, director, nullptr);
                }
            }
        }
        if (observingWrites && cameraWatchdog.Expired(GetTickCount64())) {
            cameraFailure = "没有在摄影渲染帧确认镜头写入，已交还相机。";
            ReleaseCamera(il);
            return false;
        }
        // Keep graph control on Tick, but read the final pose only after Unity evaluates it.
        if (cutClock && currentCameraValid && engineCamera.started && cameraDirector &&
            !ending.count && hifMotion<0 && !venueCameraMotionReady && !shots.empty() && observingWrites) {
            if (!engineCamera.Control(il,il.gcTarget(cameraDirector),seconds,false,false)) {
                ReleaseCamera(il);
                return false;
            }
            outputSample={true,useLiveZoom,useLiveDepth,showLetterbox,ownerScene,seconds,EngineLiveTransport::playbackClock==2};
            return true;
        }
        return PresentCamera(il,camera,transform,useLiveZoom,useLiveDepth,showLetterbox,ownerScene,
                             seconds,hifMotion,alignment,playing,seeking,false);
    }

    bool PresentCamera(UnityIl2CppBridge& il,void* camera,void* transform,bool useLiveZoom,
                       bool useLiveDepth,bool showLetterbox,int ownerScene,double seconds,
                       int hifMotion,const Vec& alignment,bool playing,bool seeking,bool evaluated) {
        RestoreOutputHeight(il);
        // Evaluate from Unity's automatic projection on every sample, including paused cuts.
        // The matrix override belongs only to the independent Stage output camera.
        if (presetProjectionActive && !il.InvokeSetter(resetProjection, camera, nullptr)) {
            ReleaseCamera(il);
            return false;
        }
        presetProjectionActive = false;
        const bool useHif = hifCameraReady && hifMotion >= 0 && hifMotion < static_cast<int>(hifCameras.size());
        if (ending.count) {
            if(!SampleEndingView(il,camera,transform,seconds,playing,seeking)) {
                cameraFailure="原生结局机位未能接管舞台相机。";
                ReleaseCamera(il);
                return false;
            }
        } else if (useHif || venueCameraMotionReady) {
            const auto& shot = useHif ? hifCameras[hifMotion] : venueCameraMotion;
            const auto time = useHif ? seconds : std::fmod(std::max(0.0, seconds), std::max(0.001, shot.poseCurves[0].EndTime()));
            sampledFocalLength = shot.focalCurve.Sample(time);
            if (sampledFocalLength <= 0 || !SampleAuthoredCamera(il, shot, nullptr, time,
                    LiveVerticalFieldOfView(sampledFocalLength, liveLensSensorHeight, 40.f), currentCamera)) {
                ReleaseCamera(il);
                return false;
            }
            const auto mark = layout.Sample(0, seconds);
            const float yaw = mark[4] * 0.017453292519943295f;
            const float x = currentCamera.position[0], z = currentCamera.position[2];
            currentCamera.position = {x * std::cos(yaw) + z * std::sin(yaw) + mark[0] + alignment[0],
                currentCamera.position[1] + mark[1] + alignment[1],
                z * std::cos(yaw) - x * std::sin(yaw) + mark[2] + alignment[2]};
            currentCamera.rotation = ComposeRotation({0.f, std::sin(yaw * .5f), 0.f, std::cos(yaw * .5f)},
                                                     currentCamera.rotation);
            cameraShot = -1;
            cameraPoseSampleTime = seconds;
            nativeCameraSample = false;
            authoredCameraSample = sampledAuthoredPoseValid = true;
            sampledAuthoredPose = currentCamera;
            nativeHeightApplied = nativeHeightOnlyPose = false;
            useLiveDepth = false;
        } else {
            if (shots.empty() || !cameraDirector) { ReleaseCamera(il); return false; }
            // The transport clock is single precision. Match its representable cut boundary,
            // then use the authored double-precision start to evaluate the selected camera.
            if(cutClock && cutTrace.enabled && cutTrace.budget) {
                cutTrace.request=evaluated?outputSample.request:seconds;
                cutTrace.master=cutClock->MasterTime(il);
                cutTrace.light=cutClock->LightingDirectorTime(il,0);
                cutTrace.equipment=cutClock->LightingDirectorTime(il,1);
            }
            const float transportTime = static_cast<float>(seconds);
            auto it = std::upper_bound(shots.begin(), shots.end(), transportTime,
                [](float time, const Shot& shot) { return time < static_cast<float>(shot.start); });
            if (it != shots.begin()) --it;
            cameraShot = static_cast<int>(it - shots.begin());
            const double cameraSeconds = transportTime == static_cast<float>(it->start) ? it->start : seconds;
            const bool startingEngineCamera = engineLive && !engineCamera.started;
            const auto shotTime = std::min(cameraSeconds, it->end - 0.00001);
            if (!evaluated && !(engineLive ? engineCamera.Control(il, il.gcTarget(cameraDirector), shotTime, !playing, seeking) :
                Evaluate(il, il.gcTarget(cameraDirector), shotTime))) {
                ReleaseCamera(il);
                return false;
            }
            if (startingEngineCamera && nativeCameraBinding && rebindCameraOutputs)
                il.InvokeSetter(rebindCameraOutputs, il.gcTarget(cameraDirector), nullptr);
            auto* shot = il.gcTarget(it->transform);
            if (!shot) { ReleaseCamera(il); return false; }
            const auto timelinePosition = il.ReadValue<Vec>(getPosition, shot, {NAN, NAN, NAN});
            const bool sourceHeightController = nativeCameraBinding && PrepareSourceHeightController(il, *it);
            nativeCameraSample = false;
            if (cutTrace.enabled) cutTrace.active=-1;
            bool blending = false;
            if (auto* brain = stageOutput.Brain(il); brain && nativeCameraBinding &&
                il.InvokeSetter(manualBrainUpdate, brain, nullptr) && il.Invoke(brainOutput, brain) == camera) {
                auto* used = il.Invoke(activeVirtualCamera, brain);
                blending = il.ReadBool(activeBlend, brain);
                nativeCameraSample = used && ((it->lensComponent && used == il.gcTarget(it->lensComponent)) ||
                    (blending && std::any_of(shots.begin(), shots.end(), [&](const Shot& entry) {
                        return entry.lensComponent && il.gcTarget(entry.lensComponent) == used;
                    })));
                if (cutTrace.enabled && cutTrace.budget && used && !blending) {
                    if (nativeCameraSample) cutTrace.active=cameraShot;
                    else for (int n : {cameraShot-1,cameraShot+1}) {
                        if (n>=0 && n<int(shots.size()) && shots[n].lensComponent &&
                            il.gcTarget(shots[n].lensComponent)==used) cutTrace.active=n;
                    }
                }
            }
            float liveFocal = it->focalLength;
            if (it->lensComponent && lensField && focalLengthField && boxField && readField) {
                auto* component = il.gcTarget(it->lensComponent);
                auto* lens = component ? boxField(lensField, component) : nullptr;
                float focal = 0.f;
                if (lens) readField(lens, focalLengthField, &focal);
                if (std::isfinite(focal) && focal > 0.f) liveFocal = focal;
            }
            if (nativeCameraSample && blending && getCameraFocalLength) {
                const float blendedFocal = il.ReadValue<float>(getCameraFocalLength, camera, NAN);
                if (std::isfinite(blendedFocal) && blendedFocal > 0.f) liveFocal = blendedFocal;
            }
            const auto localTime = (std::clamp(cameraSeconds, it->start, it->end) - it->start) * it->focalSpeed + it->focalClipIn;
            if (it->focalCurve.HasKeys() && !(nativeCameraSample && blending)) {
                const float authored = it->focalCurve.Sample(localTime);
                if (std::isfinite(authored) && authored > 0.f) liveFocal = authored;
            }
            const float fov = LiveVerticalFieldOfView(liveFocal, liveLensSensorHeight, it->fov);
            sampledFocalLength = liveFocal;
            currentCamera = nativeCameraSample ?
                CameraPose{il.ReadValue<Vec>(getPosition, transform), il.ReadValue<Quat>(getRotation, transform),
                           il.ReadValue<float>(getFov, camera, fov)} :
                CameraPose{il.ReadValue<Vec>(getPosition, shot), il.ReadValue<Quat>(getRotation, shot), fov};
            sampledBrainPose = currentCamera;
            cameraPoseSampleTime = seconds;
            authoredCameraSample = !(nativeCameraSample && blending) &&
                SampleAuthoredCamera(il, *it, shot, localTime, fov, currentCamera);
            sampledAuthoredPose = currentCamera;
            sampledAuthoredPoseValid = authoredCameraSample;
            nativeHeightSource = sourceHeightController ? "source" : "none";
            nativeHeightApplied = nativeCameraSample && sourceHeightController && UseNativeCameraHeight();
            nativeHeightOnlyPose = false;
            if (nativeHeightApplied) {
                const auto basePosition = sampledAuthoredPoseValid ? sampledAuthoredPose.position : timelinePosition;
                currentCamera = sampledBrainPose;
                authoredCameraSample = false;
                if (!blending && std::isfinite(basePosition[0]) && std::isfinite(basePosition[2])) {
                    currentCamera.position[0] = basePosition[0];
                    currentCamera.position[2] = basePosition[2];
                    nativeHeightOnlyPose = true;
                }
            } else if (nativeCameraSample && sourceHeightController && !blending && !sampledAuthoredPoseValid) {
                currentCamera = {il.ReadValue<Vec>(getPosition, shot), il.ReadValue<Quat>(getRotation, shot), fov};
                authoredCameraSample = true;
            }
        }
        const auto finite = [](float v) { return std::isfinite(v); };
        if(panoramaMask) SamplePanorama(il,seconds);
        currentCameraValid = std::all_of(currentCamera.position.begin(), currentCamera.position.end(), finite) &&
            std::all_of(currentCamera.rotation.begin(), currentCamera.rotation.end(), finite) &&
            std::any_of(currentCamera.rotation.begin(), currentCamera.rotation.end(), [](float v) { return v != 0; });
        if (currentCameraValid && ((nativeCameraSample && !authoredCameraSample && !nativeHeightOnlyPose) ||
                                   WriteCamera(il, camera, transform, currentCamera))) {
            ShiftOutputHeight(il,transform);
            ++cameraPoseSamples;
            const auto width = il.ReadValue<int>(getScreenWidth, nullptr);
            const auto height = il.ReadValue<int>(getScreenHeight, nullptr);
            const float aspect = width > 0 && height > 0 ? static_cast<float>(width) / height : 0.f;
            const float barHeight = showLetterbox ? LetterboxBarHeight(aspect, liveLensAspect) : 0.f;
            const bool requested = showLetterbox && barHeight > 0.f;
            const bool rendersToTexture = !stageOutput.RendersDirectly(il);
            textureLetterbox = requested && rendersToTexture;
            const bool continuous = engineLive && playing && !seeking;
            auto* presentation = rendersToTexture ? PhotographyUiRoot(il, ownerScene, width, height, continuous) : nullptr;
            presentationFit.Update(il, presentation, textureLetterbox, liveLensAspect);
            ApplyFilmGate(il, camera, barHeight);
            UpdatePresetProjection(il, camera, useLiveZoom, sampledFocalLength, rendersToTexture, presentation, aspect);
            const bool needsOverlay = requested && !presentationFit.Active();
            auto* controls = needsOverlay ? PhotographyControlsGroup(il, ownerScene) : nullptr;
            letterbox.Update(il, controls, needsOverlay, barHeight);
            usePresetDepth = useLiveDepth;
            DiscoverFocusVolumes(il, continuous);
            lightingProbe.SetBokehBudget(useLiveDepth && budgetBokeh && firstSongBokeh &&
                cameraShot >= 0 && shots[cameraShot].start >= 50. && shots[cameraShot].start < 55.);
            UpdateDepth(il, il.ReadValue<int>(faceProbeFrame, nullptr, -1), false);
            SyncCameraOverlays(il,camera);
            AimCameraSpotlights(il, camera);
            // Both deferred Timeline shots and direct camera selections arrive
            // here. Track the last successful view even while parked or seeking.
            const int view=ending.count ? ending.active : useHif ? hifMotion : cameraShot;
            const int previous=std::exchange(presentedShot,view);
            const bool realtime=evaluated ? outputSample.realtime : EngineLiveTransport::playbackClock==2;
            if (realtime && playing && !seeking && previous>=0 && view>=0 && previous!=view) {
                const bool held=stageOutput.SettleCut(il);
                if (cameraLog.write) {
                    const auto msg="[GakuStage] camera cut protection t="+std::to_string(seconds)+
                        " from="+std::to_string(previous)+" to="+std::to_string(view)+" held="+std::to_string(held);
                    cameraLog.write(cameraLog.context,held?GAKU_LOG_INFO:GAKU_LOG_WARNING,msg.c_str());
                }
            }
            return true;
        }
        ReleaseCamera(il);
        return false;
    }
};
}

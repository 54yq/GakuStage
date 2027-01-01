#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <chrono>
#include "PerformanceHandoff.hpp"
#include <shellapi.h>

#include "../include/GakuPlugin.h"
#include "../include/GakuActorsModelScale.h"
#include "StageFreeCamera.hpp"
#include "../include/GakuWebPanel.h"
#include "../include/GakuStageApi.h"
#include "../include/GakuAutoToolsRegistry.h"
#include "StagePhotographyScene.hpp"
#include "StagePhotographyUi.hpp"
#include "../include/GakuStageSceneOwnership.h"
#include "../include/GakuStageMotionInput.h"
#include "../include/GkJsonLite.hpp"
#include "UnityStageRuntime.hpp"
#include "NativeExamContract.hpp"
#include "StageGpuRetirement.hpp"
#include "StagePaths.hpp"
#include "LocalifyLyrics.hpp"
#include "SubtitleDisplay.hpp"
#include "StageFrameCap.hpp"
#include "StageAntialiasing.hpp"
#include "ExternalPackages.hpp"
#include "NativeStageDownload.hpp"
#include "StageUpdate.hpp"
#include "StageOctoCacheRepair.hpp"
#include "StageResourceVersion.hpp"
#include "MeniGeometryRuntime.hpp"
#include "RoarTimeline.hpp"
#include "NativeStageAudio.hpp"

#include "CachedStageAudio.hpp"
#include "SceneBgmSuppressor.hpp"
#include "PhotographyAudioIsolation.hpp"
#include "CampusExamAudio.hpp"
#include "NativePerformance.hpp"
#ifdef GAKUSTAGE_EXAM_TRIAL
#include "ExamPhotoTrial.hpp"
#endif
#include "StagePhoto.hpp"
#include "StageCoverUpdates.hpp"
#include "StageMovie.hpp"
#include "MotionCapture.hpp"
#include "PhotographyLighting.hpp"
#include "ExternalPerformance.hpp"
#include "NativeStageEquipment.hpp"
#include "NativeStageSky.hpp"
#include "NativeStageProbes.hpp"
#include "NativeCriProbe.hpp"
#include "NativeMonitorProbe.hpp"
#include "NativeHeightCodeProbe.hpp"

#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unordered_map>
#include <mutex>
#include <optional>
#include <string>

namespace GakuStage {

constexpr char kPluginId[] = "gakustage";
constexpr char kPluginName[] = "GakuStage";
constexpr unsigned kPhotographySuppressedTracks = (1u << 0) | (1u << 4);
static std::string FaceOptionsJson(const GakuStage::NativePerformance& performance) {
    const auto encode = [](const std::wstring& value) {
        const auto bytes = std::filesystem::path(value).u8string();
        return ExternalPackages::JsonString(std::string(bytes.begin(), bytes.end()));
    };
    std::string json = "[";
    for (size_t slot = 0; slot < nativeActorSlots; ++slot) {
        if (slot) json += ',';
        const auto& choice = performance.FaceChoice(slot);
        json += "{\"selected\":" + encode(choice) + ",\"vocalFace\":" +
            encode(performance.VocalFaceChoice(slot)) + ",\"boundVocalFace\":" +
            encode(std::wstring(performance.BoundVocalFaceChoice(slot))) + ",\"choices\":[";
        bool first = true;
        for (const auto& character : performance.FaceChoices(slot)) {
            if (!first) json += ',';
            first = false;
            json += encode(character);
        }
        json += "]}";
    }
    return json + "]";
}

#include "StageVersion.generated.h"
constexpr char kPluginVersion[] = GAKUSTAGE_VERSION;

struct StageFrameRate {
    uint64_t windowStart{}, previousCount{};
    double fps{-1.0};

    void Update(uint64_t now, uint64_t count) {
        if (!windowStart) {
            windowStart = now;
            previousCount = count;
        } else if (now - windowStart >= 1000) {
            fps = (count - previousCount) * 1000.0 / (now - windowStart);
            windowStart = now;
            previousCount = count;
        }
    }

    std::string Json(uint64_t now) const {
        return fps >= 0 && now - windowStart < 1500 ? std::to_string(fps) : "null";
    }
};

struct StageRuntimeState {
    StageFrameRate liveFrameRate{}, cameraFrameRate{};
    uint64_t stageTicks{};
    std::atomic<DWORD> hiddenAOThread{};
    std::atomic<uint64_t> actorAODraws{}, hiddenAOSkips{};
    bool measureStageRender{};
    bool measureCameraSamples{};
    std::mutex mutex;
    GakuStageSourceKind sourceKind = GAKU_STAGE_SOURCE_NONE;
    GakuStageMountStatus mountStatus = GAKU_STAGE_STATUS_IDLE;
    bool enabled = false;
    bool requirePhotographyInput = false;
    bool outsidePhotography = false;
    std::atomic<bool> ownsPhotographyBackground{false};
    const char* photographyBlockReason = "";
    ULONGLONG motionHandoffStarted = 0, nextRoomProbe = 0;
    ULONGLONG backgroundMissingSince = 0;
    uint64_t externalOwnerSession = 0;
    int32_t externalOwnerScene = 0;
    bool gradeEnabled = true;
    bool contactShadowsEnabled = true;
    float timeSeconds = 0.0f;
    float durationSeconds = 0.0f;
    float shadowSize = 1.0f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    float offsetZ = 0.0f;
    float yawDegrees = 0.0f;
    StallSample stall{};
    std::uint64_t lastStageFrames{}, lastStageWrites{};
    std::string activeStageId;
    std::string activeAssetKey;
    UnityIl2CppBridge il2cpp;
    StageResourceVersion resourceVersion;
    StageCoverUpdates coverUpdates;
    StageUpdate updater;
    void* exitSweep{};
    LiveBundleMountRunner runner;
    LiveBundleMountRunner roarRunner;
    NativeLiveBinder liveBinder;
    RoarTimeline roarTimeline;
    NativePerformance roarPerformance;
    StageCaptureDirectory captureDirectory;
    StagePhoto photo;
    StageMovie movie;
    MotionCapture motionCapture;
    bool captureShutdown{};
    NativeStageEquipment stageEquipment;
    NativeStageSky stageSky;
    NativeStageProbes stageProbes;
    unsigned lightingGroups = NativeStageEquipment::all;
    ActorSlotSwitches actorPropsEnabled = allActorSlotsEnabled;
    ActorSlotSwitches actorSweatEnabled = allActorSlotsEnabled;
    bool subtitlesEnabled = true;
    bool subtitleOverlayEnabled = false;
    bool keepSubtitleOverlay = false;
    bool subtitleChineseEnabled = true;
    SubtitleLineStyle subtitleOriginalStyle, subtitleChineseStyle;
    LocalifyLyrics::Dictionary subtitleTranslations;
    LocalifyLyrics::Catalog localifyLyrics;
    LocalifyLyrics::Dictionary activeLyrics;
    std::string subtitleStyleJson = "{}";
    GakuMotion::jsonlite::Value performanceProfile;
    std::string performanceAudio;
    std::string performanceAudioVersion, performanceSinger;
    bool autoVocalActor = true, automaticVocal = false;
    bool hideUnboundActors = true;
    bool motionActorVisibility = false;
    bool motionOwnsActorPose = false;
    int pendingVocalActor{};
    float performanceDuration = 0;
    std::array<int, nativeActorSlots> performanceCast{};
    // One attempt sequence per mount, independent of panel polling or stage ID.
    struct LiveCast {
        bool managed{}, pending{};
        unsigned failures{};
        void Begin(bool native, bool standalone, std::string_view version) {
            managed=pending=native && !standalone && !version.starts_with("ending-");
            failures=0;
        }
        template<class Cast,class Actors,class Ready,class Eligible>
        bool Select(Cast& cast,const Actors& roster,Ready ready,Eligible eligible) {
            if(!pending) return false;
            if(std::any_of(cast.begin(),cast.end(),[](int id){return id!=0;})){
                pending=false;
                return false;
            }
            bool selected=false;
            for(size_t slot=0;slot<cast.size();++slot){
                if(!ready(slot)) continue;
                for(const auto& actor:roster){
                    if(!actor.id || std::find(cast.begin(),cast.end(),actor.id)!=cast.end() ||
                       !eligible(slot,actor)) continue;
                    cast[slot]=actor.id;
                    selected=true;
                    break;
                }
            }
            return selected;
        }
        bool Retry(){return pending && (pending=++failures<4);}
    } liveCast;
    std::array<PerformerPlacement, nativeActorSlots> performancePlacements{};
    bool performanceCamera = false;
    struct MotionCameraHandoff {
        uint32_t abiVersion, structSize;
        uint32_t (*request)(uint32_t);
        uint32_t (*isReleased)();
    } motionCameraHandoff{};
    uint64_t motionCameraDeadline{};
    bool requestMotionCamera = false;
    bool requestMotionPose{}, poseYielded{}, pairedMotion{};
    void ClaimMotion() {
        using namespace PerformanceHandoff;
        const uint32_t mask = (requestMotionPose ? Pose : 0u) |
            (requestMotionCamera && WantsPresetCamera() ? Camera : 0u);
        if (!mask) return;
        Service peer{};
        pairedMotion = Query(host, Motion, peer);
        if (!pairedMotion) {
            requestMotionPose = poseYielded = false;
            return; // Existing camera-only handshake for older Motion.
        }
        const auto released = peer.release(mask);
        if (mask & Pose) {
            requestMotionPose = poseYielded = !(released & Pose);
            motionOwnsActorPose = poseYielded;
            if (!poseYielded) roarActorSeekPending = true;
        }
        if (mask & Camera) requestMotionCamera = !(released & Camera);
    }
    void ReleaseMotionCamera() {
        if (motionCameraHandoff.request) motionCameraHandoff.request(0);
        motionCameraHandoff = {};
        motionCameraDeadline = 0;
        requestMotionCamera = false;
    }
    StageFreeCamera freeCamera;
    std::optional<bool> freeCameraRequest;
    bool presetCameraSuspended = false;
    bool WantsPresetCamera() const { return performanceCamera && !presetCameraSuspended; }
    bool nativeOcclusionTest = false;
    bool nativeOcclusionTestApplied = false;
    StageFrameCap frameRate;
    bool exportingOffline{};
    StageAntialiasing antialiasing;
    bool performanceLiveZoom = true;
    bool performanceLiveDepth = true;
    bool performanceLetterbox = false;
    ActorSlotSwitches freezePausedHead = allActorSlotsEnabled;
    ActorSlotSwitches performanceStagePupils = allActorSlotsEnabled;
    const char* performanceError = nullptr;
    RoarAudio roarAudio;
    CampusExamAudio examAudio;
    std::string examMusic;
    struct VocalCut {
        RoarAudio next;
        std::string version, audio;
        GakuMotion::jsonlite::Value profile;
        double boundary{};
        ULONGLONG deadline{};
        bool Active() const {return next.Ready();}
        void Clear(){
            if(boundary) next.CancelScheduled();
            next.Reset();
            boundary=0;
            profile={};
        }
    } vocalCut;
    double audioStatusPosition = 0;
    double pendingMusicSeek = -1;
    bool musicEndHeld = false;
    void ResetMusicClock() {
        pendingMusicSeek=-1;
        musicEndHeld=false;
        audioStatusPosition=0;
        nextAudioStatusSample=0;
    }
    ULONGLONG nextAudioStatusSample = 0;
    int64_t monitorStatusFrame = -1;
    ULONGLONG nextMonitorStatusSample = 0;
    std::optional<bool> pendingGobo02Track;
    PhotographyLighting originalEnvironmentLighting;
    PhotographyLighting originalActorLighting;
    PhotographyLighting originalBackgroundColliders;
    external::SceneForces liveBackground;
    external::CostumeShadow liveShadows;
    bool originalBackgroundCollidersReady = false;
    bool suppressOriginalColliders = false;
    int32_t originalEnvironmentScene = 0;
    int32_t originalPhotographyOwnerScene = 0;
    bool originalEnvironmentLightingReady = false;
    PhotographyLighting stageLighting;
    PhotographyLighting roarLighting;
    bool stageLightingReady = false;
    bool roarLightingReady = false;
    bool roarAudioAttempted = false;
    bool cachedAudioPending = false;
    CachedStageAudio cachedAudio;
    NativeOctoDownload::Ticket initialAudioDownload;
    struct PendingVocal {
        std::string version, wav;
        GakuMotion::jsonlite::Value profile;
        NativeOctoDownload::Ticket download;
    };
    CachedStageAudio cachedVocal;
    std::optional<PendingVocal> pendingVocal;
    std::optional<std::string> requestedVocalVersion;
    bool preservePhotography = false;
    bool muteSceneBgm = false;
    StagePhotographyUi photographyUi;
    bool wasInPhotography = false;
    bool sceneBgmAutoOpened = false;
    SceneBgmSuppressor sceneBgm;
    PhotographyAudioIsolation photographyAudio;
    bool roarMuted = false;
    bool roarLoop = false;
    bool examLoop = true;
    bool& PlaybackLoop() {
        // Endings can use the same environment but have a versioned song profile.
        return performanceAudioVersion.empty() &&
            (performanceProfile.FloatPath("hifActorDuration", 0.f) > 0.f ||
             performanceProfile.BoolPath("venueEffects", false)) ? examLoop : roarLoop;
    }
    float roarVolume = 1.f;
    bool roarSeekPending = false;
    GakuMotion::jsonlite::Value venueProfile;
    bool venueMarksActive{};
    bool roarActorSeekPending = false;
    struct HifActorClock {
        int motion{}, mark{}, appliedMark{-1};
        double time{}, offset{}, sampled{};
        bool follow{true}, playing{}, changed{};
        // Arm only on mount. An explicit "unbound" choice must survive subsequent frames.
        bool autoCastPending{};
        int candidate{}, failures{};
        // Wait for the same candidate across two ticks. Selection alone is not a bind.
        bool Retry(int id) {
            if (!autoCastPending || !id || id!=candidate) return false;
            candidate=0;
            autoCastPending=++failures < 4;
            return autoCastPending;
        }
        void Confirm(int id, bool active) {
            if (id && candidate==id && active) autoCastPending=false;
        }
        template<class Actors, class Eligible, class Primary>
        int ChooseOnce(const Actors& actors, Eligible eligible, Primary primary) {
            if (!autoCastPending) return 0;
            int choice = 0;
            for (const auto& actor : actors) {
                if (!actor.id || !eligible(actor)) continue;
                if (!choice) choice = actor.id;
                if (primary(actor)) { choice = actor.id; break; }
            }
            if (candidate!=choice) { candidate=choice; return 0; }
            return choice;
        }
    } hifActor;

    bool SwitchExamMusic(const std::string& name) {
        if (!ExamActorTrack() || !externalProfileId.empty() || !performanceAudioVersion.empty()) return false;
        if (!name.empty() && !FindExamCue(name)) return false;
        if (examMusic!=name || examAudio.Failed()) {
            examMusic=name;
            examAudio.Retry();
            pendingMusicSeek=-1;
        }
        return true;
    }

    bool ExamActorTrack() const {
        return performanceProfile.FloatPath("hifActorDuration", 0.f) > 0.f;
    }
    int loggedBackgroundPlayer = -1;
    std::string_view loggedBackgroundStatus{};
    ULONGLONG nextBackgroundLog{};
    unsigned roarTracks = RoarTimeline::allTracks;
    std::string roarBundle;
    struct AwaitOriginal {
        std::string id, version;
    };
    std::optional<AwaitOriginal> awaitingOriginal;
    std::shared_ptr<const StageTimelineMemory> timelineMemory;
    bool roarFailed = false;
    bool roarPlaying = false;
    StageStartGate startGate;
    LivePrerender prerender;
    bool preparedPlay{}, prerenderDone{}, resumeAfterCapture{};
    int capturePlayer=-1;
    double captureStamp{};
    unsigned captureWait{};
    bool checkResumedPose{};
    bool roarEndHeld = false;
    std::array<float, 3> roarOffset{};
    ExternalPackages packages;
    external::Show show;
    bool autoStartExternal{}, externalAutoCast{};
    std::string externalProfileId;
    NativeStageDownload nativeDownload;
    StageOctoCacheRepair cacheRepair;
    meni::GeometryRuntime meniGeometry;
    bool useMeniGeometry = false;
    bool meniPlaying = false;
    bool meniFollow = false, meniMotion = false;
    std::array<int,4> meniPlacement{};
    std::wstring pluginsDir;
    std::wstring uiDir;
    std::wstring assetsDir;
    GakuWebPanelEventSink eventSink = nullptr;
    void* eventSinkUserData = nullptr;
    GakuHostApi host{};
    GakuLogService logService{};
    bool hasLogService = false;
};

inline StageRuntimeState& State() {
    static StageRuntimeState instance;
    return instance;
}

static bool StageNeedsClock(const StageRuntimeState& st){
    return st.roarPlaying || st.startGate.pending || st.preparedPlay || st.prerender.Blocks() ||
        (st.meniPlaying && !st.meniFollow) || (st.hifActor.playing && !st.hifActor.follow) ||
        st.mountStatus==GAKU_STAGE_STATUS_LOADING || st.awaitingOriginal.has_value() || st.exportingOffline;
}

static GakuStatus CaptureCommandImpl(const char* op,uint64_t ticket,const char* options,
                                     GakuStageCaptureStateV1* out,bool extended,
                                     uint64_t frames,const char* wavPath) noexcept {
    if(!out)return GAKU_E_INVALID_ARGUMENT;
    if(out->structSize && out->structSize<sizeof(*out))return GAKU_E_SIZE;
    *out={GAKU_STAGE_CAPTURE_VERSION,sizeof(*out)};
    if(!op)return MotionCapture::Error(*out,GAKU_E_INVALID_ARGUMENT,"缺少拍摄操作。");
    try{
        auto& st=State();
        std::unique_lock lock(st.mutex,std::try_to_lock);
        // The panel may be racing one ordinary Stage tick. Bound the wait,
        // and never wait for a callback on the game thread itself.
        if(!lock && st.il2cpp.runtimeThread.load()!=GetCurrentThreadId())
            for(int i=0;i<2;++i){Sleep(1);if(lock.try_lock())break;}
        if(!lock)return MotionCapture::Error(*out,GAKU_E_UNAVAILABLE,"Stage 正在更新画面，请稍后重试。");
        if(st.captureShutdown)return MotionCapture::Error(*out,GAKU_E_SHUTTING_DOWN,"Stage 拍摄服务已关闭。");
        const std::string_view action(op);
        const bool occupied=st.movie.Busy() || st.photo.Busy() || st.exportingOffline || st.prerender.Blocks();
        if(action=="openMovie" || action=="openPhoto"){
            st.motionCapture.Command("status",ticket,nullptr,*out,st.pluginsDir,occupied);
            const auto plugins=st.pluginsDir;
            lock.unlock();
            std::string result;
            if(auto* issue=StageCaptureDirectory{}.Request(plugins,action=="openMovie","open",result))
                return MotionCapture::Error(*out,GAKU_E_UNAVAILABLE,issue);
            return GAKU_OK;
        }
        return st.motionCapture.Command(action,ticket,options,*out,st.pluginsDir,occupied,
                                        extended,frames,wavPath,StageNeedsClock(st));
    }catch(...){return MotionCapture::Error(*out,GAKU_E_INTERNAL,"无法执行拍摄操作，请检查保存目录与可用资源。");}
}

static GakuStatus CaptureCommand(const char* op,uint64_t ticket,const char* options,
                                 GakuStageCaptureStateV1* out) noexcept {
    return CaptureCommandImpl(op,ticket,options,out,false,0,nullptr);
}
static GakuStatus CaptureCommandV2(const char* op,uint64_t ticket,const char* options,
                                   uint64_t frames,const char* wavPath,GakuStageCaptureStateV1* out) noexcept {
    return CaptureCommandImpl(op,ticket,options,out,true,frames,wavPath);
}

static GakuStatus CaptureUpdateV2(uint64_t ticket,uint32_t playing,uint64_t index,uint64_t unityFrame,
                                  void* target,uint32_t* action) noexcept {
    if(!action)return GAKU_E_INVALID_ARGUMENT;
    *action=0;
    try{
        auto& st=State();
        if(st.il2cpp.runtimeThread.load()!=GetCurrentThreadId())return GAKU_E_UNAVAILABLE;
        // This endpoint is only entered from MotionTick with no Motion lock
        // held. Waiting for an outstanding UI command avoids dropping a frame.
        std::lock_guard lock(st.mutex);
        if(st.captureShutdown)return GAKU_E_SHUTTING_DOWN;
        return st.motionCapture.Frame(st.host,st.il2cpp,st.roarPerformance,
            st.hasLogService?&st.logService:nullptr,ticket,playing!=0,index,unityFrame,target,*action);
    }catch(...){return GAKU_E_INTERNAL;}
}

static GakuStatus CaptureUpdate(uint64_t ticket,uint32_t playing,uint32_t* requestPlay) noexcept {
    if(!requestPlay)return GAKU_E_INVALID_ARGUMENT;
    *requestPlay=0;
    try{
        auto& st=State();
        std::unique_lock lock(st.mutex,std::try_to_lock);
        if(!lock)return GAKU_E_UNAVAILABLE;
        if(st.captureShutdown)return GAKU_E_SHUTTING_DOWN;
        return st.motionCapture.Update(ticket,playing!=0,*requestPlay);
    }catch(...){return GAKU_E_INTERNAL;}
}

static std::string SubtitleAt(const StageRuntimeState& st, bool exportLyrics=false) {
    const auto* subtitles = st.performanceProfile.Find("subtitleCues");
    if ((!exportLyrics && !st.subtitlesEnabled) || !subtitles || !subtitles->IsArray()) return {};
    for (auto it = subtitles->arrayItems.rbegin(); it != subtitles->arrayItems.rend(); ++it) {
        if (it->FloatPath("start", -1) <= st.timeSeconds && st.timeSeconds < it->FloatPath("end", -1))
            return it->StringPath("text", "");
    }
    return {};
}

static void ApplySubtitleSettings(StageRuntimeState& st, const GakuMotion::jsonlite::Value& settings) {
    const auto read = [](const GakuMotion::jsonlite::Value* value, bool original) {
        SubtitleLineStyle style;
        style.y = original ? 7.593f : 6.f;
        style.size = 42.f;
        style.width = 100.f;
        style.outlineWidth = 0.f;
        style.alignment = original ? 258 : 514;
        style.topAligned = original;
        style.characterSpacing = original ? 0.f : 2.f;
        if (!value || !value->IsObject()) return style;
        style.x = std::clamp(value->FloatPath("x", 50), 0.f, 100.f);
        style.y = std::clamp(value->FloatPath("y", style.y), 0.f, 100.f);
        style.width = std::clamp(value->FloatPath("width", style.width), 10.f, 100.f);
        style.size = std::clamp(value->FloatPath("size", style.size), 8.f, 160.f);
        style.outlineWidth = std::clamp(value->FloatPath("outlineWidth", style.outlineWidth), 0.f, 1.f);
        style.characterSpacing = std::clamp(value->FloatPath("characterSpacing", style.characterSpacing), -100.f, 100.f);
        style.lineSpacing = std::clamp(value->FloatPath("lineSpacing", 0), -100.f, 100.f);
        const auto alignment = value->StringPath("alignment", "center");
        style.alignment = (original ? 256 : 512) | (alignment == "left" ? 1 : alignment == "right" ? 4 : 2);
        style.fontStyle = (value->BoolPath("bold", false) ? 1 : 0) | (value->BoolPath("italic", false) ? 2 : 0);
        const auto font = value->StringPath("font", style.font);
        static constexpr std::string_view fonts[]{
            "", "native", "msyh.ttc", "Deng.ttf", "simhei.ttf", "simsun.ttc", "simkai.ttf", "simfang.ttf", "msjh.ttc", "meiryo.ttc", "YuGothR.ttc", "msgothic.ttc", "msmincho.ttc", "NotoSansJP-VF.ttf", "NotoSerifJP-VF.ttf", "NotoSansSC-VF.ttf", "NotoSerifSC-VF.ttf"
        };
        if (std::find(std::begin(fonts), std::end(fonts), font) != std::end(fonts)) style.font = font;
        const auto rgb = [](const std::string& hex, unsigned fallback) {
            if (hex.size() != 7 || hex.front() != '#' || hex.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos)
                return fallback;
            return static_cast<unsigned>(std::stoul(hex.substr(1), nullptr, 16));
        };
        style.shadowEnabled = value->BoolPath("shadowEnabled", style.shadowEnabled);
        const auto shadow = rgb(value->StringPath("shadowColor", ""), 0x212121);
        style.shadowColor = {((shadow >> 16) & 255) / 255.f, ((shadow >> 8) & 255) / 255.f,
                             (shadow & 255) / 255.f, std::clamp(value->FloatPath("shadowOpacity", 100), 0.f, 100.f) / 100.f};
        style.shadowOffsetX = std::clamp(value->FloatPath("shadowOffsetX", style.shadowOffsetX), -1.f, 1.f);
        style.shadowOffsetY = std::clamp(value->FloatPath("shadowOffsetY", style.shadowOffsetY), -1.f, 1.f);
        style.shadowDilate = std::clamp(value->FloatPath("shadowDilate", style.shadowDilate), -1.f, 1.f);
        style.shadowSoftness = std::clamp(value->FloatPath("shadowSoftness", style.shadowSoftness), 0.f, 1.f);
        const auto color = rgb(value->StringPath("color", ""), 0xffffff);
        const auto outline = rgb(value->StringPath("outline", ""), 0);
        style.color = {((color >> 16) & 255) / 255.f, ((color >> 8) & 255) / 255.f,
                       (color & 255) / 255.f, std::clamp(value->FloatPath("opacity", 100), 0.f, 100.f) / 100.f};
        style.outline = {static_cast<uint8_t>(outline >> 16), static_cast<uint8_t>(outline >> 8),
                         static_cast<uint8_t>(outline), 255};
        return style;
    };
    st.subtitleChineseEnabled = settings.BoolPath("chineseEnabled", true);
    st.subtitleOriginalStyle = read(settings.Find("original"), true);
    st.subtitleChineseStyle = read(settings.Find("chinese"), false);
}

static std::string SubtitleTranslation(const StageRuntimeState& st, const std::string& original) {
    const auto begin = original.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const auto end = original.find_last_not_of(" \t\r\n");
    const auto key = original.substr(begin, end - begin + 1);
    if (auto it = st.activeLyrics.find(LocalifyLyrics::Trim(key)); it != st.activeLyrics.end() && !it->second.empty())
        return it->second;
    const auto translated = st.subtitleTranslations.find(key);
    return translated != st.subtitleTranslations.end() ? translated->second : std::string{};
}

// Keep startup non-blocking. The isolated helper owns the consent dialog.
static bool OfferLegacyCleanup(const std::filesystem::path& plugins, bool manual = false, std::string active = {}) {
    if (plugins.empty()) return false;
    const auto dir = plugins / L"GakuStage/Prepare";
    std::error_code ec;
    for (const auto* name : {L"python.exe", L"stage_legacy_cleanup.py", L"legacy-1.4.0.json", L"versions.tsv"})
        if (!std::filesystem::is_regular_file(dir / name, ec)) return false;
    const auto exe = dir / L"python.exe";
    std::wstring cmd = L"\"" + exe.wstring() + L"\" -I -B -X utf8 stage_legacy_cleanup.py " +
        std::to_wstring(GetCurrentProcessId());
    if (manual) cmd += L" --manual";
    if (!active.empty()) {
        auto name = std::filesystem::path(std::u8string(active.begin(),active.end())).filename().wstring();
        if (name.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789_-.") == std::wstring::npos)
            cmd += L" --keep=" + name;
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION child{};
    if (CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                       CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, dir.c_str(), &si, &child)) {
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        return true;
    }
    return false;
}

static void InitDirectories(HMODULE selfModule) {
    wchar_t pathBuf[MAX_PATH * 2]{};
    DWORD len = GetModuleFileNameW(selfModule, pathBuf, static_cast<DWORD>(std::size(pathBuf)));
    if (len == 0 || len >= std::size(pathBuf)) return;
    std::filesystem::path dllPath(pathBuf);
    std::filesystem::path pluginsDir = dllPath.parent_path();
    auto& st = State();
    st.pluginsDir = pluginsDir.wstring();
    swingConfig.file=pluginsDir.parent_path()/L"Configs/gakumas.localify/localization.json";
    st.frameRate.Load(pluginsDir);
    st.antialiasing.Load(pluginsDir);
    st.uiDir = InstalledStagePath(pluginsDir / L"GakuStage/UI", pluginsDir / L"GakuStage.UI").wstring();
    st.assetsDir = StageAssetsPath(pluginsDir).wstring();
    stageResources.Bind(st.assetsDir);
    std::error_code ec;
    std::filesystem::create_directories(st.assetsDir, ec);
    std::string subtitleError;
    GakuMotion::jsonlite::Value translations;
    const auto dictionary = (std::filesystem::path(st.uiDir) / L"lyrics_zh.json").u8string();
    if (GakuMotion::jsonlite::ParseFile(std::string(dictionary.begin(), dictionary.end()), translations, subtitleError)) {
        for (auto& [original, translation] : translations.objectMembers)
            if (translation.IsString()) st.subtitleTranslations.insert_or_assign(std::move(original), std::move(translation.stringValue));
    }
    GakuMotion::jsonlite::Value subtitleSettings;
    std::ifstream input(InstalledStagePath(StageConfigDirectory(pluginsDir) / L"SubtitleStyle.json",
                        pluginsDir / L"GakuStage.SubtitleStyle.json"),
                        std::ios::binary);
    std::string json((std::istreambuf_iterator<char>(input)), {});
    if (json.size() <= 8192 && GakuMotion::jsonlite::ParseText(json.c_str(), subtitleSettings, subtitleError) &&
        subtitleSettings.IsObject()) st.subtitleStyleJson = std::move(json);
    st.keepSubtitleOverlay = subtitleSettings.BoolPath("keepOverlay", false);
    ApplySubtitleSettings(st, subtitleSettings);
}

static std::string ResolveBundleFullPath(const std::string& fileName);

static std::string VocalCharacter(const GakuMotion::jsonlite::Value& profile, std::string_view version) {
    if (version.starts_with("ending-") && version.size() >= 15) return std::string(version.substr(11, 4));
    if (!version.empty() && IsStageVocalVersion(version)) return std::string(version.substr(6));
    const auto resource = profile.StringPath("vocalResource", "");
    const auto end = resource.find("_true");
    if (end == std::string::npos || end < 5 || resource[end - 5] != '-') return {};
    return resource.substr(end - 4, 4);
}

static bool CommitStageVocal(StageRuntimeState& st, const std::string& version, const std::string& audio,
                             const GakuMotion::jsonlite::Value& profile, RoarAudio& replacement) {
    auto& cut=st.vocalCut;
    if (cut.Active() || !replacement.Ready()) return false;
    cut.deadline=GetTickCount64()+5000;
    cut.version=version;
    cut.audio=audio;
    cut.profile=profile;
    cut.next.Swap(replacement);
    return true;
}

// Run after advancing the stage clock, before sampling actors. Until the
// DSP boundary the original voice remains the sole audible clock owner.
static bool TickVocalCut(StageRuntimeState& st,bool ready,bool seeking) {
    auto& cut=st.vocalCut;
    if (!cut.Active()) return true;
    auto& old=st.roarAudio;
    const double clock=st.timeSeconds;
    const float volume=st.roarMuted ? 0.f : st.roarVolume;
    const bool playing=ready && st.roarPlaying && !seeking && !st.roarSeekPending;
    bool scheduled=cut.boundary!=0;
    if (!scheduled) {
        int state=cut.next.PrepareCut();
        if (state==0 && GetTickCount64()<cut.deadline) return true;
        if (state<=0) {cut.Clear();return false;}
    }
    if (scheduled && !playing) {
        cut.next.CancelScheduled();
        cut.boundary=0;
        scheduled=false;
    }
    if (scheduled) {
        cut.next.Volume(volume);
        const double now=cut.next.DspClock();
        if (std::isfinite(now) && now<cut.boundary) return true;
    } else {
        if (playing && old.Running() && cut.next.CanSchedule(old) &&
            clock+NativeStageAudioSource::lead<st.durationSeconds) {
            cut.next.Volume(volume);
            if (cut.next.ScheduleAfter(old,clock,cut.boundary)) return true;
            cut.Clear();
            return false;
        }
        // Paused, seeking, non-Unity voices, and the final partial buffer.
        cut.next.Volume(0.f);
        if (!cut.next.Seek(clock) || (playing && !cut.next.Playing(true))) {
            cut.Clear();
            return false;
        }
    }
    st.cachedAudio.Cancel();
    st.initialAudioDownload={};
    st.cachedAudioPending=false;
    cut.next.InheritBundle(old);
    old.Swap(cut.next);
    cut.boundary=0;
    cut.next.Volume(0.f);
    old.Volume(volume);
    cut.next.Reset();
    st.performanceAudio=cut.audio;
    st.performanceAudioVersion=cut.version;
    st.performanceSinger=VocalCharacter(cut.profile,cut.version);
    st.roarPerformance.ReadVocalFaceChoices(cut.profile);
    cut.profile={};
    st.roarAudioAttempted=true;
    st.roarActorSeekPending=true;
    return true;
}

// Sample immediately before the endpoint so the ending frame remains visible.
static float LastLiveFrame(float duration) {
    return std::nextafter(duration, 0.f);
}

static bool HoldLiveEnding(const StageRuntimeState& st) {
    return st.sourceKind == GAKU_STAGE_SOURCE_NATIVE_LIVE &&
        st.performanceProfile.FloatPath("hifActorDuration", 0.f) <= 0.f;
}

// Full local profiles always win. The packaged vocal override can only change singer data.
static std::string NativeProfilePath(const std::string& id, const std::string& suffix) {
    auto path = ResolveBundleFullPath(id + suffix + ".performance.json");
    if (path.empty() && suffix.starts_with("-vocal-"))
        path = ResolveBundleFullPath(id + suffix + ".vocal.json");
    return path;
}

static bool ReadStageProfile(const std::string& path, const std::string& id,
                             GakuMotion::jsonlite::Value& profile, std::string& error) {
    using namespace GakuMotion::jsonlite;
    if (path.empty() || !stageResources.Json(path, profile, error)) return false;
    if (!path.ends_with(".vocal.json")) return true;
    if (!profile.IsObject() || profile.StringPath("stage", "") != id ||
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) return false;
    Value base;
    auto native = std::filesystem::path(std::u8string(path.begin(), path.end()));
    auto file = (native.parent_path() / (id + ".performance.json")).u8string();
    if (!stageResources.Json(std::string(file.begin(), file.end()), base, error) ||
        base.StringPath("stage", "") != id || base.IntPath("version", 0) != 1) return false;
    for (auto& [key, value] : profile.objectMembers) {
        if (key == "stage") continue;
        if (key != "audio" && key != "performanceVersion" && key != "vocalFaceChoices" &&
            key != "vocalResource") return false;
        auto existing = std::find_if(base.objectMembers.rbegin(), base.objectMembers.rend(),
            [&](const auto& pair) { return pair.first == key; });
        if (existing != base.objectMembers.rend()) existing->second = std::move(value);
        else base.objectMembers.emplace_back(key, std::move(value));
    }
    profile = std::move(base);
    return true;
}

static bool SwitchStageVocal(StageRuntimeState& st, std::string_view version) {
    if (!CanSwitchStageVocal(st.performanceAudioVersion, version) || st.sourceKind != GAKU_STAGE_SOURCE_NATIVE_LIVE ||
        st.roarRunner.step != LiveBundleMountRunner::Step::Active || st.performanceDuration <= 0.f)
        return false;
    if (version.starts_with("vocal-") && NativeProfilePath(st.activeAssetKey, "-" + std::string(version)).empty()) {
        const auto base = ResolveBundleFullPath(st.activeAssetKey + ".performance.json");
        GakuMotion::jsonlite::Value profile;
        std::string error;
        if (base.empty() || !stageResources.Json(base, profile, error) ||
            VocalCharacter(profile, {}) != version.substr(6)) return false;
        version = {};
    }
    if (st.vocalCut.Active()) {
        st.requestedVocalVersion=std::string(version);
        return true;
    }
    if (st.pendingVocal && st.pendingVocal->version == version) return true;
    if (st.performanceAudioVersion == version && st.roarAudio.Ready()) {
        st.cachedVocal.Cancel();
        st.pendingVocal.reset();
        return true;
    }
    const auto suffix = version.empty() ? std::string{} : "-" + std::string(version);
    const auto path = NativeProfilePath(st.activeAssetKey, suffix);
    GakuMotion::jsonlite::Value profile;
    std::string error;
    if (!ReadStageProfile(path, st.activeAssetKey, profile, error) ||
        profile.IntPath("version", 0) != 1 || profile.StringPath("stage", "") != st.activeAssetKey ||
        (!version.empty() && profile.StringPath("performanceVersion", "") != version) ||
        profile.StringPath("timeline", "") != st.performanceProfile.StringPath("timeline", "") ||
        !(std::abs(profile.FloatPath("durationSeconds", NAN) - st.performanceDuration) <= 0.05f))
        return false;
    const auto audio = ResolveBundleFullPath(profile.StringPath("audio", ""));
    st.pendingVocal.reset();
    st.cachedVocal.Cancel();
    RoarAudio native;
    if (NativeStageAudio::Open(st.il2cpp, st.pluginsDir, st.activeAssetKey, version, native,
                               st.hasLogService ? &st.logService : nullptr)) {
        return CommitStageVocal(st, std::string(version), audio, profile, native);
    }
    auto download = NativeStageAudio::Download(st.il2cpp, st.pluginsDir, st.activeAssetKey, version);
    if (download) {
        st.pendingVocal = StageRuntimeState::PendingVocal{
            std::string(version), audio, std::move(profile), std::move(download)};
        return true;
    }
    if (st.cachedVocal.Start(st.pluginsDir, st.activeAssetKey, st.performanceDuration, version)) {
        st.pendingVocal = StageRuntimeState::PendingVocal{std::string(version), audio, std::move(profile)};
        return true;
    }
    RoarAudio replacement;
    return !audio.empty() && replacement.Open(std::filesystem::path(std::u8string(audio.begin(), audio.end()))) &&
        CommitStageVocal(st, std::string(version), audio, profile, replacement);
}

static constexpr char kVocalSwitchError[] = "该音源未准备好，或不兼容当前时间轴。已保留当前音源。";

static void PollStageVocal(StageRuntimeState& st, GakuLogService* log) {
    if (!st.pendingVocal) return;
    auto& download = st.pendingVocal->download;
    const auto outcome = NativeOctoDownload::Poll(st.il2cpp, download);
    if (!outcome) return;
    RoarAudio replacement;
    if (download) {
        const bool downloaded = *outcome;
        auto pending = std::move(*st.pendingVocal);
        st.pendingVocal.reset();
        if (downloaded && NativeStageAudio::Open(st.il2cpp, st.pluginsDir, st.activeAssetKey,
                pending.version, replacement, log) &&
            CommitStageVocal(st, pending.version, pending.wav, pending.profile, replacement)) {
            if (log && log->write) log->write(log->context, GAKU_LOG_INFO,
                "[GakuStage] Downloaded native vocal prepared.");
        } else {
            st.performanceError = kVocalSwitchError;
            if (log && log->write) log->write(log->context, GAKU_LOG_WARNING,
                "[GakuStage] Native vocal download or load failed; continuing the current audio.");
        }
        return;
    }
    const auto result = st.cachedVocal.Poll(replacement);
    if (result == CachedStageAudio::Result::Pending) return;
    auto pending = std::move(*st.pendingVocal);
    st.pendingVocal.reset();
    const bool cached = result == CachedStageAudio::Result::Ready;
    if ((cached || (!pending.wav.empty() && replacement.Open(
            std::filesystem::path(std::u8string(pending.wav.begin(), pending.wav.end()))))) &&
        CommitStageVocal(st, pending.version, pending.wav, pending.profile, replacement)) {
        if (log && log->write) log->write(log->context, GAKU_LOG_INFO,
            (std::string("[GakuStage] Vocal switch prepared from ") + (cached ? "Octo: " : "WAV: ") +
            (pending.version.empty() ? "default" : pending.version)).c_str());
    } else {
        st.performanceError = kVocalSwitchError;
        if (log && log->write)
            log->write(log->context, GAKU_LOG_WARNING, "[GakuStage] Vocal switch failed; continuing the current audio.");
    }
}

static void ConfigureExternalTracks(StageRuntimeState& st,const std::string& id,bool example,float seconds){
    st.show.Configure(example,seconds);
    if(example)return;
    GakuMotion::jsonlite::Value cfg;
    std::string error;
    auto manifest=st.packages.Asset(id,"stage.json");
    if(!manifest.empty() && GakuMotion::jsonlite::ParseFile(external::MotionPathToUtf8(manifest),cfg,error)
        && cfg.IntPath("version",0)==1 && cfg.StringPath("scene","")==id.substr(id.find('/')+1)) st.show.ReadProps(cfg);
}

// The timeline scene owns the clone. Move it before the normal Live root translation
// so fallback offsets, visibility and scene unload also cover the authored layout.
static bool AttachEnvironmentPrefab(UnityIl2CppBridge& il, int scene,
                                    const std::vector<void*>& dependencies, const std::string& key) {
    if (!scene || !key.starts_with("mdl_env_grp_audition-00_") ||
        key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) return false;
    auto* object = il.FindClass("UnityEngine", "Object");
    auto* go = il.FindClass("UnityEngine", "GameObject");
    auto* manager = il.FindClass("UnityEngine.SceneManagement", "SceneManager");
    if (!object || !go || !manager || !il.cAssetBundle) return false;
    auto* contains = il.classGetMethod(il.cAssetBundle, "Contains", 1);
    auto* load = il.FindMethodWithParams(il.cAssetBundle, "LoadAsset", 2, "String", "System.Type");
    auto* instantiate = il.FindMethodWithParams(object, "Instantiate", 1, "UnityEngine.Object");
    auto* move = il.classGetMethod(manager, "MoveGameObjectToScene", 2);
    auto* destroy = il.classGetMethod(object, "Destroy", 1);
    if (!contains || !load || !instantiate || !move || !destroy) return false;
    void* args[]{il.stringNew(key.c_str()), il.typeGetObject(il.classGetType(go))};
    if (!args[0] || !args[1]) return false;
    for (auto* handle : dependencies) {
        auto* bundle = il.gcTarget(handle);
        if (!bundle || !il.ReadValue<bool>(contains, bundle, false, args)) continue;
        auto* prefab = il.Invoke(load, bundle, args);
        if (!prefab) continue;
        void* source[]{prefab};
        auto* clone = il.Invoke(instantiate, nullptr, source);
        if (!clone) return false;
        void* placement[]{clone, &scene};
        il.Invoke(move, nullptr, placement);
        if (il.ReadSceneHandle(clone) == scene) return true;
        il.Invoke(destroy, nullptr, placement);
        return false;
    }
    return false;
}

// A battle or screen choice can share the scene without sharing its timeline.
// Keep the public id for the panel and the original scene name for Unity.
static const char* ExamAliasScene(std::string_view id) {
    if (id == "env_3d_prod_hifstage-00-00-noon-exam-final02")
        return "env_3d_prod_hifstage-00-00-noon";
    if (id == "env_3d_prod_audition-02-00-noon-exam-easy" ||
        id == "env_3d_prod_audition-02-00-noon-exam-hard")
        return "env_3d_prod_audition-02-00-noon";
    if (id == "env_3d_live_audition-00-00-noon-exam-easy" ||
        id == "env_3d_live_audition-00-00-noon-exam-hard" ||
        id == "env_3d_live_audition-00-00-noon-exam-veryhard")
        return "env_3d_live_audition-00-00-noon";
    return nullptr;
}

static bool ExamCourtyard(std::string_view id) {
    return id == "env_3d_live_courtyard-00-00-noon" ||
           id == "env_3d_live_courtyard-00-00-evening" ||
           id == "env_3d_live_courtyard-00-01-noon";
}

template<class String>
static bool ExamScene(const String& id) {
    const auto name = std::filesystem::path(id).u8string();
    if (name == u8"env_3d_prod_hifstage-00-00-noon" || name.starts_with(u8"env_3d_prod_hifstage-00-00-noon.bundle.")) return true;
    for (char number : std::string_view("0123")) {
        auto key = std::u8string(u8"env_3d_prod_audition-0") + char8_t(number) + u8"-00-noon";
        if (name == key || name.starts_with(key + u8".bundle")) return true;
    }
    return false;
}

static bool MountNativeStageLocked(bool mayPrepare, const char* assetKey, std::string_view variant,
        std::string packageId={},std::string scenePath={},std::string profileFile={}, std::string examMusic={}) {
    if (variant.size() > 40 || !std::all_of(variant.begin(), variant.end(), [](char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-';
    })) return false;
    if (!assetKey || !assetKey[0]) return false;
    auto& st = State();
    if(st.motionCapture.Offline())return false;
    const bool externalProfile=!packageId.empty();
    const std::string requestedId(assetKey);
    const auto aliasScene = externalProfile ? nullptr : ExamAliasScene(requestedId);
    if (aliasScene) {
        if (!variant.empty()) return false;
        assetKey = aliasScene;
    }
    auto packagePath=[&](const std::string& relative){
        return external::MotionPathToUtf8(st.packages.Asset(packageId,relative));
    };
    std::string resolved = externalProfile ? scenePath : ResolveBundleFullPath(std::string(assetKey) + ".bundle");
    if (resolved.empty()) {
        constexpr std::string_view suffix = ".octo.tsv";
        const auto index = ResolveBundleFullPath(std::string(assetKey) + ".bundle" + std::string(suffix));
        if (!index.empty() && !ResolveBundleFullPath(std::string(assetKey) + ".bundle.deps").empty()) {
            const auto path = std::filesystem::path(std::u8string(index.begin(), index.end()));
            if (path.parent_path() == std::filesystem::path(st.assetsDir) ||
                path.parent_path() == std::filesystem::path(st.pluginsDir) / L"GakuStage.Assets")
                resolved = index.substr(0, index.size() - suffix.size());
        }
    }
    if (resolved.empty()) resolved = ResolveBundleFullPath(std::string(assetKey) + ".unity3d");
    if (resolved.empty()) {
        if (st.hasLogService) {
            const auto message = std::string("[GakuStage] No prepared native bundle for ") + assetKey;
            st.logService.write(st.logService.context, GAKU_LOG_WARNING, message.c_str());
        }
        return false;
    }
    std::string bundle, audio;
    std::shared_ptr<const StageTimelineMemory> prepared;
    float performanceDuration = 0;
    GakuMotion::jsonlite::Value performanceProfile;
    if (variant.starts_with("venue-ending-")) return false;
    const auto suffix = variant.empty() ? std::string{} : "-" + std::string(variant);
    const bool courtyard = !externalProfile && variant.empty() && ExamCourtyard(assetKey);
    const auto profilePath = externalProfile ? packagePath(profileFile) :
        NativeProfilePath(requestedId, courtyard ? "-exam" : suffix);
    GakuMotion::jsonlite::Value profile;
    std::string profileError;
    if (!profilePath.empty() && (externalProfile ? GakuMotion::jsonlite::ParseFile(profilePath, profile, profileError) :
        ReadStageProfile(profilePath, assetKey, profile, profileError)) &&
        profile.IntPath("version", 0) == 1 && (externalProfile || profile.StringPath("stage", "") == assetKey)) {
        const auto timeline = profile.StringPath("timeline", "");
        const float duration = profile.FloatPath("durationSeconds", 0.f);
        if (timeline.ends_with(".bundle") && std::isfinite(duration) && duration > 0 && duration <= 3600) {
            if (!externalProfile) prepared = st.cacheRepair.Prepared(std::filesystem::path(st.assetsDir) / timeline);
            if (!externalProfile && NativeTimelineSource::Ordinary(timeline)) {
                if (!prepared || prepared->original.timeline.path.empty()) {
                    // The C API need not know about the panel's cache.prepare RPC.
                    // Accept the request asynchronously, but never mount a stale file.
                    if (mayPrepare && examMusic.empty() && st.cacheRepair.Start(
                            st.assetsDir,st.pluginsDir,true,std::string(assetKey)+suffix)) {
                        st.awaitingOriginal=StageRuntimeState::AwaitOriginal{assetKey,std::string(variant)};
                        return true;
                    }
                    if (st.hasLogService && st.logService.write)
                        st.logService.write(st.logService.context,GAKU_LOG_WARNING,
                            "[GakuStage] Original timeline unavailable. Run stage.cache.prepare before mountNative.");
                    return false;
                }
                GakuMotion::jsonlite::Value direct;
                direct.type = GakuMotion::jsonlite::Type::Bool;
                direct.boolValue = true;
                profile.objectMembers.emplace_back("nativeVocalSources",std::move(direct));
            }
            bundle = prepared ? prepared->path :
                externalProfile ? packagePath("Timelines/"+timeline) : ResolveBundleFullPath(timeline);
            if (!bundle.empty()) {
                performanceDuration = duration;
                const auto wav=profile.StringPath("audio","");
                audio = externalProfile ? packagePath("Audio/"+wav) : ResolveBundleFullPath(wav);
                if(externalProfile && !wav.empty() && (audio.empty() || !wav.ends_with(".wav"))) return false;
                performanceProfile = std::move(profile);
            }
        }
    }
    if(externalProfile && bundle.empty()) return false;
    if ((aliasScene || courtyard) && (bundle.empty() ||
        performanceProfile.FloatPath("hifActorDuration", 0.f) <= 0)) return false;
    if (!variant.empty() && (bundle.empty() ||
        performanceProfile.StringPath("performanceVersion", "") != variant ||
        (audio.empty() && !NativeStageAudio::HasSource(st.pluginsDir, assetKey, variant) &&
         !CachedStageAudio::HasSource(st.pluginsDir, assetKey, variant)))) return false;
    if (!examMusic.empty() && (externalProfile || !variant.empty() ||
        performanceProfile.FloatPath("hifActorDuration", 0.f) <= 0 ||
        !FindExamCue(examMusic))) return false;
    st.examMusic=std::move(examMusic);
    st.venueProfile = {};
    const auto venuePath = externalProfile || !variant.empty() ?std::string{}:ResolveBundleFullPath(std::string(assetKey) + ".venue.json");
    GakuMotion::jsonlite::Value venue;
    if (!venuePath.empty() && stageResources.Json(venuePath, venue, profileError) &&
        venue.IntPath("version", 0) == 1 && venue.StringPath("stage", "") == assetKey)
        st.venueProfile = std::move(venue);
    st.movie.Interrupt();
    st.roarBundle = std::move(bundle);
    st.timelineMemory = std::move(prepared);
    if (st.timelineMemory) st.cacheRepair.Consume(st.timelineMemory);
    st.performanceDuration = performanceDuration;
    st.performanceAudio = std::move(audio);
    st.performanceProfile = std::move(performanceProfile);
    st.activeLyrics.clear();
    if (!externalProfile && st.performanceProfile.Find("subtitleCues")) {
        st.localifyLyrics.Load(std::filesystem::path(st.pluginsDir).parent_path() / L"PluginData/gakumas.localify");
        st.activeLyrics = st.localifyLyrics.Select(st.performanceProfile.StringPath("timeline", ""));
    }
    st.performanceAudioVersion = variant;
    st.automaticVocal = variant.empty();
    st.hifActor = {};
    st.hifActor.autoCastPending = !externalProfile && variant.empty() && st.ExamActorTrack();
    st.performanceSinger = VocalCharacter(st.performanceProfile, variant);
    st.autoVocalActor = st.performanceProfile.FloatPath("hifActorDuration", 0.f) <= 0.f;
    st.pendingVocalActor = 0;
    if (st.roarBundle.empty() && std::string_view(assetKey) == "env_3d_live_jsna006-00-noon") {
        st.roarBundle = ResolveBundleFullPath("roar-stage-timeline.bundle");
        st.performanceAudio = ResolveBundleFullPath("roar-live.wav");
    }
    if (st.roarBundle.empty()) {
        st.roarBundle = ResolveBundleFullPath(std::string(assetKey) + "-stage-timeline.bundle");
    }
    st.performanceCast = {};
    st.performancePlacements = {};
    st.performanceCamera = false;
    st.performanceError = nullptr;
    st.roarFailed = false;
    st.roarEndHeld = false;
    st.show.tracks.reset();
    st.externalProfileId=packageId;
    if(externalProfile) ConfigureExternalTracks(st,packageId,false,performanceDuration);
    st.externalAutoCast=externalProfile;
    st.liveCast.Begin(!externalProfile,st.ExamActorTrack() || st.performanceProfile.BoolPath("venueEffects",false),variant);
    st.prerender={}; st.startGate={}; st.preparedPlay=st.prerenderDone=false;
    st.roarPlaying = externalProfile;
    st.roarSeekPending = externalProfile;
    st.roarActorSeekPending = false;
    st.roarTracks = RoarTimeline::allTracks;
    st.requirePhotographyInput = true;
    st.photographyBlockReason = "";
    st.motionHandoffStarted = 0;
    st.backgroundMissingSince = 0;
    st.externalOwnerSession = 0;
    st.externalOwnerScene = 0;
    st.useMeniGeometry = false;
    st.meniPlaying = false;
    st.timeSeconds = st.durationSeconds = 0.0f;
    st.runner.expectedBackground = 0;
    st.sourceKind = GAKU_STAGE_SOURCE_NATIVE_LIVE;
    st.enabled = true;
    st.activeStageId = requestedId;
    // Environment ownership does not prove that the baked occlusion data is valid.
    st.nativeOcclusionTest = false;
    st.nativeOcclusionTestApplied = false;
    st.activeAssetKey = externalProfile ? "external-package" : assetKey;
    st.ownsPhotographyBackground.store(true);
    const auto resolvedPath = std::filesystem::path(std::u8string(resolved.begin(), resolved.end()));
    st.photographyUi.Arm();
    st.runner.RequestMount(resolved, resolvedPath.parent_path() == std::filesystem::path(st.assetsDir) ||
        resolvedPath.parent_path() == std::filesystem::path(st.pluginsDir) / L"GakuStage.Assets");
    st.mountStatus = GAKU_STAGE_STATUS_LOADING;
    return true;
}

static bool MountNativeStageVersion(const char* assetKey, std::string_view variant,
        std::string packageId={},std::string scenePath={},std::string profileFile={},std::string examMusic={}) {
    auto& st = State();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.awaitingOriginal.reset();
    return MountNativeStageLocked(true,assetKey,variant,std::move(packageId),std::move(scenePath),
                                  std::move(profileFile),std::move(examMusic));
}

static bool MountNativeStageImpl(const char* assetKey) {
    return MountNativeStageVersion(assetKey, {});
}

static std::string ResolveBundleFullPath(const std::string& fileName) {
    auto& st = State();
    const auto file = std::filesystem::path(std::u8string(fileName.begin(), fileName.end()));
    if (file.empty() || file != file.filename() || file.has_root_path()) return {};
    std::error_code error;
    const auto plugins = std::filesystem::path(st.pluginsDir);
    if(fileName==meni::bundle) {
        const auto path=st.packages.Asset(meni::bundle, "Scenes/meni-shuki-rush-scene.bundle");
        if(!path.empty()) { auto bytes=path.u8string(); return {bytes.begin(),bytes.end()}; }
    }
    // Older installations may still have standalone Unity bundles in the legacy directory.
    const std::filesystem::path roots[]{std::filesystem::path(st.assetsDir), plugins / L"GakuStage.Assets",
        plugins / L"GakuStage/ExternalStage", plugins / L"GakuStage.ExternalStage",
        plugins / L"GakuMotion.ExternalStage"};
    for (const auto& root : roots) {
        const auto candidate = root / file;
        if (std::filesystem::is_regular_file(candidate, error) || stageResources.Has(candidate)) {
            const auto utf8 = candidate.u8string();
            return {utf8.begin(), utf8.end()};
        }
    }
    return {};
}

static bool MountResolvedExternalBundle(const char* bundlePath, const std::string& resolved,
                                        bool requirePhotographyInput, bool meniGeometry,
                                        std::unique_ptr<external::Tracks> tracks={},bool autoplay=false) {
    if (resolved.empty()) return false;
    auto& st = State();
    std::lock_guard<std::mutex> lock(st.mutex);
    if(st.motionCapture.Offline())return false;
    st.awaitingOriginal.reset();
    st.movie.Interrupt();
    st.roarBundle.clear();
    st.timelineMemory.reset();
    st.performanceCast = {};
    st.performancePlacements = {};
    st.performanceCamera = false;
    st.performanceError = nullptr;
    st.roarFailed = false;
    st.roarEndHeld = false;
    st.prerender={}; st.startGate={}; st.preparedPlay=st.prerenderDone=false;
    st.roarPlaying = false;
    st.roarSeekPending = false;
    st.roarActorSeekPending = false;
    st.roarTracks = RoarTimeline::allTracks;
    st.requirePhotographyInput = requirePhotographyInput;
    st.externalProfileId.clear();
    st.show.tracks=std::move(tracks);
    st.autoStartExternal=autoplay;
    if(autoplay){
        st.contactShadowsEnabled=true;
        st.shadowSize=1.f;
        st.show.lighting.grade=false;
    }
    st.useMeniGeometry = meniGeometry;
    st.meniFollow = st.meniMotion = false;
    st.meniPlacement = {};
    st.meniPlaying = false;
    st.timeSeconds = 0.0f;
    st.durationSeconds = std::max(meniGeometry ? meni::duration : 0.f,st.show.tracks?st.show.tracks->duration:0.f);
    st.runner.expectedBackground = 0;
    st.photographyBlockReason = "";
    st.motionHandoffStarted = 0;
    st.backgroundMissingSince = 0;
    st.externalOwnerSession = 0;
    st.externalOwnerScene = 0;
    st.sourceKind = GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE;
    st.enabled = true;
    st.activeStageId = bundlePath;
    ConfigureExternalTracks(st,st.activeStageId,meniGeometry,st.durationSeconds);
    st.activeAssetKey = resolved;
    st.ownsPhotographyBackground.store(true);
    st.photographyUi.Arm();
    st.runner.RequestMount(resolved);
    st.mountStatus = GAKU_STAGE_STATUS_LOADING;
    return true;
}

static bool MountExternalBundle(const char* bundlePath, bool requirePhotographyInput, bool meniGeometry = false) {
    return bundlePath && MountResolvedExternalBundle(bundlePath, ResolveBundleFullPath(bundlePath),
                                                       requirePhotographyInput, meniGeometry);
}

static const char* MountCatalogBundle(const std::string& name) {
    return MountResolvedExternalBundle(name.c_str(), State().packages.Resolve(name), true, false)
        ? nullptr : "舞台包不存在或格式不受支持。";
}

static bool MountExternalBundleImpl(const char* bundlePath) {
    return MountExternalBundle(bundlePath, true);
}

static bool UnmountStageImpl() {
    auto& st = State();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.awaitingOriginal.reset();
    if (st.enabled || st.runner.mountedSceneHandle || st.roarRunner.mountedSceneHandle)
        st.freeCameraRequest = false; // release our lease on the Unity thread
    st.movie.Interrupt();
    st.enabled = false;
    st.show.tracks.reset();
    st.roarBundle.clear();
    st.timelineMemory.reset();
    st.performanceCast = {};
    st.performancePlacements = {};
    st.performanceCamera = false;
    st.performanceError = nullptr;
    st.roarFailed = false;
    st.roarEndHeld = false;
    st.prerender={}; st.startGate={}; st.preparedPlay=st.prerenderDone=false;
    st.roarPlaying = false;
    st.roarSeekPending = false;
    st.roarActorSeekPending = false;
    st.roarTracks = RoarTimeline::allTracks;
    st.requirePhotographyInput = false;
    st.photographyBlockReason = "";
    st.motionHandoffStarted = 0;
    st.backgroundMissingSince = 0;
    st.useMeniGeometry = false;
    st.meniPlaying = false;
    st.timeSeconds = st.durationSeconds = 0.0f;
    st.sourceKind = GAKU_STAGE_SOURCE_NONE;
    const bool pending = st.runner.mountedSceneHandle || st.runner.opHandle ||
        st.roarRunner.mountedSceneHandle || st.roarRunner.opHandle;
    st.runner.RequestUnmount();
    st.roarRunner.RequestUnmount();
    st.mountStatus = pending ? GAKU_STAGE_STATUS_LOADING : GAKU_STAGE_STATUS_IDLE;
    if (!pending) st.ownsPhotographyBackground.store(false);
    st.externalProfileId.clear();
    st.activeStageId.clear();
    st.activeAssetKey.clear();
    return true;
}

static bool GetStatusImpl(GakuStageStatusSnapshot* outSnapshot) {
    if (!outSnapshot) return false;
    auto& st = State();
    std::lock_guard<std::mutex> lock(st.mutex);
    std::memset(outSnapshot, 0, sizeof(*outSnapshot));
    outSnapshot->apiVersion = kGakuStageApiVersion;
    outSnapshot->sourceKind = static_cast<int32_t>(st.sourceKind);
    outSnapshot->mountStatus = static_cast<int32_t>(st.mountStatus);
    if (st.mountStatus==GAKU_STAGE_STATUS_LOADED && st.prerender.Blocks())
        outSnapshot->mountStatus=st.prerender.Pending()?GAKU_STAGE_STATUS_LOADING:GAKU_STAGE_STATUS_FAILED;
    if (st.awaitingOriginal) outSnapshot->mountStatus=GAKU_STAGE_STATUS_LOADING;
    outSnapshot->enabled = st.enabled;
    outSnapshot->gradeEnabled = st.show.lighting.grade;
    outSnapshot->followMotionClock = st.sourceKind==GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE && st.meniFollow;
    outSnapshot->actorAmbientEnabled = st.show.lighting.FollowStrength()>0;
    outSnapshot->contactShadowsEnabled = st.contactShadowsEnabled;
    outSnapshot->timeSeconds = st.timeSeconds;
    outSnapshot->durationSeconds = st.durationSeconds;
    outSnapshot->shadowSize = st.shadowSize;
    outSnapshot->offsetX = st.useMeniGeometry ? st.meniPlacement[0] * .01f : 0.f;
    outSnapshot->offsetY = st.useMeniGeometry ? st.meniPlacement[1] * .01f : 0.f;
    outSnapshot->offsetZ = st.useMeniGeometry ? st.meniPlacement[2] * .01f : 0.f;
    outSnapshot->yawDegrees = st.useMeniGeometry ? st.meniPlacement[3] * 1.f : 0.f;
    strncpy_s(outSnapshot->activeStageId, st.activeStageId.c_str(), _TRUNCATE);
    strncpy_s(outSnapshot->activeAssetKey, st.activeAssetKey.c_str(), _TRUNCATE);
    return true;
}

// Retain the existing public service layout for older clients.
static void PushMotionClockImpl(float, bool) {}

static_assert(offsetof(GakuStageServiceV1, structSize) == 4);
static_assert(offsetof(GakuStageServiceV1, MountNativeStage) == 8);
static_assert(offsetof(GakuStageServiceV1, GetStatus) == 32);
static GakuStageServiceV1 g_service{
    kGakuStageApiVersion, sizeof(GakuStageServiceV1),
    &MountNativeStageImpl,
    &MountExternalBundleImpl,
    &UnmountStageImpl,
    &GetStatusImpl,
    &PushMotionClockImpl,
};

// ---- GakuWebPanelServiceV1 implementation ----
static GakuStatus WebPanel_GetAssets(void*, GakuWebPanelAssetsV1* output) {
    if (!output) return GAKU_E_INVALID_ARGUMENT;
    auto& st = State();
    output->abiVersion = GAKU_WEB_PANEL_VERSION;
    output->structSize = sizeof(GakuWebPanelAssetsV1);
    output->assetsDir = st.uiDir.c_str();
    output->entryPath = L"index.html";
    output->virtualHost = L"gakustage.ui.local";
    return GAKU_OK;
}

static void WebPanel_OnShow(void*) {}
static void WebPanel_OnHide(void*) {}
static void WebPanel_OnUiTick(void*) {}

static void WebPanel_SetEventSink(void*, GakuWebPanelEventSink sink, void* userData) {
    auto& st = State();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.eventSink = sink;
    st.eventSinkUserData = userData;
}

using GakuMotion::jsonlite::Value;

static const char* HandleCameraRequest(const std::string& method, const Value* params, std::string& result) {
    auto& st = State();
    std::lock_guard lock(st.mutex);
    const auto& camera = st.freeCamera;
    if (method == "stage.camera.setEnabled") {
        const auto* enabled = params ? params->Find("enabled") : nullptr;
        if (!enabled || !enabled->IsBool()) return "请选择开启或关闭自由视角。";
        if (enabled->boolValue && !camera.ready) return "当前场景的相机尚未就绪。";
        st.freeCameraRequest = enabled->boolValue;
    }
    const char* message = !camera.registered ? "需要支持相机控制的 GakuLoader。" :
        camera.actorsOwn && !camera.active ? "Actors 正在使用自由视角，点击即可接管。" : camera.message;
    result = std::string(R"({"available":)") + (camera.registered ? "true" : "false") +
        R"(,"canEnable":)" + (camera.ready ? "true" : "false") +
        R"(,"enabled":)" + (camera.active ? "true" : "false") +
        R"(,"handoffPending":)" + ((camera.pending || camera.reconnecting) ? "true" : "false") +
        R"(,"commandQueued":)" + (st.freeCameraRequest.has_value() ? "true" : "false") +
        R"(,"message":)" + ExternalPackages::JsonString(message) + "}";
    return nullptr;
}

static void SetNativePlaying(StageRuntimeState& st,bool requested){
    if (requested && st.prerender.Blocks()) return;
    if (!requested) { st.startGate={}; st.preparedPlay=false; }
    if (requested && st.musicEndHeld && st.examAudio.Ready()) {
        st.musicEndHeld=false;
        st.pendingMusicSeek=0;
    }
    if (requested && !st.roarPlaying) {
        if (st.prerender.phase==LivePrerender::Phase::Ready && st.timeSeconds==0 &&
            !st.roarSeekPending && !st.roarActorSeekPending && !st.roarEndHeld) {
            st.preparedPlay=true;
            st.roarPlaying=true;
            st.prerender={};
            return;
        }
        st.prerender={};
        if (st.runner.independentLive && st.roarPerformance.EngineLive()) st.startGate.Arm();
        if (st.roarEndHeld || st.timeSeconds >= st.durationSeconds) {
            st.timeSeconds = 0;
            st.roarActorSeekPending = true;
        }
        st.roarEndHeld = false;
        st.roarSeekPending = true;
    }
    st.roarPlaying = requested;
}
static void SetExternalPlaying(StageRuntimeState& st,bool requested){
    st.meniPlaying = requested;
    if (st.meniPlaying && st.timeSeconds >= st.durationSeconds) {st.timeSeconds = 0.f;st.show.seek=true;}
}
static bool CanSyncNative(const StageRuntimeState& st){
    return !st.roarBundle.empty() && st.durationSeconds>0 && st.roarRunner.step==LiveBundleMountRunner::Step::Active;
}
static bool CanSyncExternal(const StageRuntimeState& st){
    return st.sourceKind==GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE && !st.meniFollow && st.durationSeconds>0 && st.show.issue.empty();
}

// Stable across panel recreation. Only identifies the current game run for UI notices.
static const std::string& GameRunId() {
    static const auto id=[] {
        FILETIME created{}, exited{}, kernel{}, user{};
        GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
        return std::to_string(GetCurrentProcessId())+"-"+std::to_string(created.dwHighDateTime)+
            "-"+std::to_string(created.dwLowDateTime);
    }();
    return id;
}

static GakuStatus WebPanel_HandleMessage(void*, const char* requestJson,
    uint32_t responseCapacity, char* responseJson, uint32_t* requiredBytes) {
    Value request;
    std::string error;
    if (!requestJson || !GakuMotion::jsonlite::ParseText(requestJson, request, error) || !request.IsObject()) {
        return GAKU_E_INVALID_ARGUMENT;
    }
    const auto requestId = request.IntPath("id", 0);
    const auto method = request.StringPath("method", "");
    const auto* params = request.Find("params");
    const char* failure = nullptr;
    std::string result;
    if(method=="stage.movie.status"){
        auto& st=State();
        std::lock_guard lock(st.mutex);
        if(st.captureShutdown)return GAKU_E_SHUTTING_DOWN;
        Value query{};
        failure=st.movie.Command(&query,st.pluginsDir,st.activeStageId,false,false,result);
    }else if(method=="stage.captureDirectory" && params){
        auto& st=State();
        std::lock_guard lock(st.mutex);
        if(st.captureShutdown)return GAKU_E_SHUTTING_DOWN;
        const auto op=params->StringPath("op","");
        if(op=="choose" && (st.movie.Busy() || st.photo.Busy() || st.motionCapture.Busy()))failure="请等待拍摄结束后再设置目录。";
        else failure=st.captureDirectory.Request(st.pluginsDir,params->BoolPath("movie",false),op,result);
    } else if (method == "stage.movie") {
        if(params && params->StringPath("op","")=="start" && (!responseJson || responseCapacity<512)){
            if(requiredBytes)*requiredBytes=512;
            return GAKU_E_SIZE;
        }
        auto& st=State();
        std::lock_guard lock(st.mutex);
        if(st.captureShutdown)return GAKU_E_SHUTTING_DOWN;
        const bool stopPlayback=params && params->StringPath("op","")=="stop" &&
            st.mountStatus==GAKU_STAGE_STATUS_LOADED && st.movie.CanStopFor(st.activeStageId);
        if(params && st.motionCapture.Busy() && (params->StringPath("op","")=="start" || params->StringPath("op","")=="stop"))
            failure="Motion 正在拍摄，请等待拍摄结束后再录像。";
        else if(params && params->StringPath("op","")=="start" && st.prerender.Blocks())
            failure="预渲染尚未完成，暂时无法录制。";
        else if(params && params->StringPath("op","")=="start" && params->BoolPath("offline",false) &&
                (!CanSyncNative(st) || st.roarPlaying || st.cachedAudioPending || st.initialAudioDownload ||
                 !st.roarPerformance.ActorSlotReady(0)))
            failure="离线导出需要接入 Live 并绑定主位角色。请等待音源就绪，暂停在入点后重试。";
        else if(params && params->StringPath("op","")=="start" && params->BoolPath("syncPlay",false) &&
           !CanSyncNative(st) && !CanSyncExternal(st))failure="当前舞台无法同步播放，请关闭同步播放。";
        else failure=st.movie.Command(params,st.pluginsDir,st.activeStageId,st.mountStatus==GAKU_STAGE_STATUS_LOADED,st.photo.Busy(),result,
            !st.roarBundle.empty() && st.roarRunner.step==LiveBundleMountRunner::Step::Active ? st.durationSeconds:0.f,st.timeSeconds,st.performanceAudioVersion,&st.roarAudio,st.frameRate.fsr.ssaa!=0);
        if(stopPlayback && !failure){
            if(CanSyncNative(st))SetNativePlaying(st,false);
            else if(CanSyncExternal(st))SetExternalPlaying(st,false);
        }
    } else if (method == "stage.photo") {
        // Size probes may be replayed by the host. Do not arm a second capture.
        if (params && params->StringPath("op","")=="take" && (!responseJson || responseCapacity<512)) {
            if(requiredBytes) *requiredBytes=512;
            return GAKU_E_SIZE;
        }
        auto& st=State();
        std::lock_guard lock(st.mutex);
        if(st.captureShutdown)return GAKU_E_SHUTTING_DOWN;
        if(st.motionCapture.Busy() && params && (params->StringPath("op","")=="take" || params->StringPath("op","")=="save"))
            failure="Motion 正在拍摄，请等待拍摄结束后再保存照片。";
        else if(st.movie.Busy() && params && params->StringPath("op","")=="take")failure="请先停止录像。";
        else failure=st.photo.Request(params,st.pluginsDir,st.activeStageId,st.mountStatus==GAKU_STAGE_STATUS_LOADED,result);
    } else if (method == "stage.camera.status" || method == "stage.camera.setEnabled") {
        failure = HandleCameraRequest(method, params, result);
    } else if (method.starts_with("stage.subtitleStyle.")) {
        auto& st = State();
        std::lock_guard lock(st.mutex);
        if (method == "stage.subtitleStyle.cancel") {
            Value saved;
            GakuMotion::jsonlite::ParseText(st.subtitleStyleJson.c_str(), saved, error);
            ApplySubtitleSettings(st, saved);
        } else if (method == "stage.subtitleStyle.save" || method == "stage.subtitleStyle.preview") {
            const auto json = params ? params->StringPath("style", "") : std::string{};
            Value style;
            if (json.empty() || json.size() > 8192 || !GakuMotion::jsonlite::ParseText(json.c_str(), style, error) ||
                !style.IsObject()) {
                failure = "歌词样式格式无效。";
            } else if (method == "stage.subtitleStyle.preview") {
                ApplySubtitleSettings(st, style);
            } else {
                const auto config = StageConfigDirectory(st.pluginsDir);
                std::error_code directoryError;
                std::filesystem::create_directories(config, directoryError);
                const auto path = config / L"SubtitleStyle.json";
                auto pending = path;
                pending += L".tmp";
                std::ofstream output(pending, std::ios::binary | std::ios::trunc);
                output << json;
                output.close();
                if (directoryError || !output || !MoveFileExW(pending.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                    failure = "无法保存歌词样式。";
                } else {
                    st.subtitleStyleJson = json;
                    const bool keepOverlay = style.BoolPath("keepOverlay", false);
                    if (st.keepSubtitleOverlay != keepOverlay) {
                        st.keepSubtitleOverlay = keepOverlay;
                        st.subtitleOverlayEnabled = keepOverlay && st.subtitlesEnabled;
                    }
                    ApplySubtitleSettings(st, style);
                }
            }
        }
        result = st.subtitleStyleJson;
    } else if (method.starts_with("stage.packages.")) {
        auto& packages = State().packages;
        if (method == "stage.packages.list") result = packages.Snapshot();
        else if (method == "stage.packages.select") {
            if (!params || !packages.Select(params->StringPath("fileName", ""))) failure = "舞台包不存在或格式不受支持。";
            else result = packages.Snapshot();
        } else if (method == "stage.packages.openFolder") {
            if (!packages.OpenFolder(params ? params->StringPath("id","") : "")) failure = "无法打开舞台包目录。";
        } else if (method == "stage.packages.beginImport") {
            if (!packages.BeginImport()) failure = "无法打开文件选择器，或已有导入正在进行。";
        } else if (method == "stage.packages.pollImport") result = packages.PollImport();
        else failure = "未知的舞台包操作。";
    } else if (method == "stage.mountNative") {
        const auto assetKey = params ? params->StringPath("id", "") : std::string{};
        if (!MountNativeStageVersion(assetKey.c_str(), params ? params->StringPath("version", "") : "",
                {}, {}, {}, params ? params->StringPath("examMusic", "") : ""))
            failure = "这个舞台或所选演出版本尚未准备。";
    } else if (method == "stage.cache.prepare") {
        auto& state = State();
        const auto id = params ? params->StringPath("id", "") : std::string{};
        const auto version = params ? params->StringPath("version", "") : std::string{};
        const auto key = id + (version.empty() ? "" : "-" + version);
        const bool lessonEnding = id.starts_with("env_3d_lesson_") && version.starts_with("ending-");
        const bool alias = ExamAliasScene(id) != nullptr;
        if ((id.find("-exam-") != std::string::npos && (!alias || !version.empty())) ||
            (!id.starts_with("env_3d_live_") && !lessonEnding && !alias && !(version.empty() && ExamScene(id))) || key.size() > 200 ||
            key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos)
            failure = "无效的内置舞台标识。";
        else if (!state.cacheRepair.Start(state.assetsDir, state.pluginsDir, true, key))
            failure = "游戏缓存检查已经在运行，请稍后重试。";
        else result = state.cacheRepair.Status();
    } else if (method == "stage.update.begin" || method == "stage.update.status") {
        auto& st=State();
        std::lock_guard lock(st.mutex);
        if (method == "stage.update.begin") {
            failure=params ? st.updater.Begin(st.pluginsDir,kPluginVersion,params->StringPath("tag",""),
                                      params->StringPath("digest","")) : "缺少版本信息。";
        }
        if (!failure) result=st.updater.Status();
    } else if (method == "stage.update.open") {
        const bool repository = params && params->StringPath("target", "") == "repository";
        const auto tag=params ? params->StringPath("tag","") : std::string{};
        std::wstring releases=L"https://github.com/54yq/GakuStage";
        if (!repository) releases+=StageUpdate::Tag(tag) ? L"/releases/tag/"+std::wstring(tag.begin(),tag.end())
                                                         : L"/releases/latest";
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", releases.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
            failure = "无法打开系统默认浏览器。";
        else result = "{}";
    } else if (method == "stage.cleanup.legacy") {
        auto& state = State();
        std::lock_guard guard(state.mutex);
        if (!OfferLegacyCleanup(state.pluginsDir, true, state.roarBundle))
            failure = "无法启动资源释放，请确认 Stage 安装包完整。";
        else result = "{}";
    } else if (method == "stage.cache.check" || method == "stage.cache.repair") {
        auto& state = State();
        const bool repair = method == "stage.cache.repair";
        const auto confirmation = params ? params->StringPath("confirmation", "") : std::string{};
        if (!state.cacheRepair.Start(state.assetsDir, state.pluginsDir, repair, {}, nullptr, confirmation))
            failure = repair ? "检查结果已失效，请重新检查并确认下载。" : "游戏缓存检查已经在运行，或无法启动。";
        else result = state.cacheRepair.Status();
    } else if (method == "stage.cache.status") {
        result = State().cacheRepair.Status();
    } else if (method == "stage.native.download") {
        const auto id = params ? params->StringPath("id", "") : std::string{};
        if (!State().nativeDownload.Start(State().assetsDir, id)) failure = "下载器不可用，或已有舞台正在下载。";
        else result = State().nativeDownload.Status();
    } else if (method == "stage.native.downloadStatus") {
        result = State().nativeDownload.Status();
    } else if (method == "stage.native.available") {
        result = "{\"ids\":[";
        bool first = true;
        std::set<std::u8string> ids;
        const std::filesystem::path roots[]{State().assetsDir,
            std::filesystem::path(State().pluginsDir) / L"GakuStage.Assets"};
        for (size_t index = 0; index < std::size(roots); ++index) {
            const auto& root = roots[index];
            if (index && root == roots[0]) continue;
            // Pair the bundle or Octo index with its dependency list in the same
            // directory. Never reuse a snapshot across downloads or refreshes.
            std::set<std::wstring> candidates;
            std::set<std::wstring> manifests;
            std::error_code error;
            for (std::filesystem::directory_iterator it(root, error), end;
                 !error && it != end; it.increment(error)) {
                auto name = it->path().filename().wstring();
                if (!name.starts_with(L"env_3d_live_") && !ExamScene(name) && !name.starts_with(L"env_3d_lesson_danceroom-00-00-noon.bundle.")) continue;
                const bool deps = name.ends_with(L".deps");
                if (deps) name.resize(name.size() - 5);
                else if (name.ends_with(L".octo.tsv")) name.resize(name.size() - 9);
                if (!name.ends_with(L".bundle") && !name.ends_with(L".unity3d")) continue;
                std::error_code statusError;
                if (it->is_regular_file(statusError))
                    (deps ? manifests : candidates).insert(std::move(name));
            }
            std::vector<std::filesystem::path> packed;
            if (!stageResources.Names(root,packed)) failure = "舞台资源库索引损坏，请检查安装文件。";
            for (const auto& file : packed) {
                auto name = file.filename().wstring();
                if (!name.starts_with(L"env_3d_live_") && !ExamScene(name) && !name.starts_with(L"env_3d_lesson_danceroom-00-00-noon.bundle.")) continue;
                if (name.ends_with(L".bundle.deps")) manifests.insert(name.substr(0,name.size()-5));
                if (name.ends_with(L".bundle.octo.tsv")) candidates.insert(name.substr(0,name.size()-9));
            }
            for (const auto& name : candidates) {
                // Preserve case-insensitive lookup on Windows for mixed-case manifests.
                if (!manifests.contains(name) &&
                    !std::filesystem::is_regular_file(root / (name + L".deps"), error)) continue;
                const auto id = std::filesystem::path(name).stem().u8string();
                if (!ids.insert(id).second) continue;
                if (!first) result += ',';
                first = false;
                result += ExternalPackages::JsonString(std::string(id.begin(), id.end()));
            }
        }
        result += "]}";
    } else if (method == "stage.frameRate") {
        auto& st = State();
        std::lock_guard lock(st.mutex);
        if(params && (st.exportingOffline||st.movie.OfflineBusy()||st.motionCapture.Offline()) &&
           (params->Find("ssaa")||params->Find("fsr")||params->Find("fsrSharp")))
            failure="请在离线导出结束后调整超采样或 FSR。";
        else failure = st.frameRate.Save(params ? params->StringPath("mode", "") : "",params);
    } else if (method == "stage.antialiasing") {
        auto& st = State();
        std::lock_guard lock(st.mutex);
        failure = st.antialiasing.Save(params ? params->StringPath("mode", "") : "");
    } else if (method == "stage.console.settings") {
        auto& st = State();
        std::lock_guard lock(st.mutex);
        const auto key = params ? params->StringPath("key", "") : std::string{};
        if (key == "subtitles" || key == "subtitleOverlay") {
            const auto* cues = st.performanceProfile.Find("subtitleCues");
            if (st.mountStatus != GAKU_STAGE_STATUS_LOADED || !cues || !cues->IsArray() || !cues->Size())
                failure = "当前舞台没有歌词轨。";
            else if (key == "subtitles") {
                st.subtitlesEnabled = params->BoolPath("value", true);
                if (!st.subtitlesEnabled) st.subtitleOverlayEnabled = false;
            } else {
                st.subtitleOverlayEnabled = st.subtitlesEnabled && params->BoolPath("value", false);
            }
        } else if (key == "gobo02Track") {
            const auto* value = params ? params->Find("value") : nullptr;
            if (st.mountStatus != GAKU_STAGE_STATUS_LOADED || !st.roarTimeline.Gobo02TrackAvailable() ||
                !value || !value->IsBool())
                failure = "当前舞台无法切换 Gobo_02 原生子轨。";
            else st.pendingGobo02Track = value->boolValue;
        } else if (key == "actorSweat") {
            if (st.mountStatus != GAKU_STAGE_STATUS_LOADED || !st.roarPerformance.ActorSweatReady())
                failure = "当前舞台没有角色出汗轨。";
            else st.actorSweatEnabled.fill(params->BoolPath("value", true));
        } else if (key == "actorProps") {
            if (st.mountStatus != GAKU_STAGE_STATUS_LOADED || !st.roarPerformance.ActorPropsReady())
                failure = "当前舞台没有可绑定的角色道具轨。";
            else st.actorPropsEnabled.fill(params->BoolPath("value", true));
        } else if (key == "nativeOcclusionTest") {
            const auto* value = params->Find("value");
            if (st.mountStatus != GAKU_STAGE_STATUS_LOADED || (st.activeStageId != "env_3d_live_hume002-00-noon" &&
                st.activeStageId != "env_3d_live_all002-00-noon" &&
                st.activeStageId != "env_3d_live_unit002-00-night") ||
                !st.roarPerformance.StageCameraOutput() || !value || !value->IsBool())
                failure = "遮挡剔除对照需要启用支持舞台的预设镜头，并提供开关值。";
            else st.nativeOcclusionTest = value->boolValue;
        } else if (key == "recoverStageCasters") {
            if (st.mountStatus != GAKU_STAGE_STATUS_LOADED || !st.performanceProfile.IsObject())
                failure = "当前摄影舞台没有原生角色预设。";
            else st.roarPerformance.SetCasterRecovery(params->BoolPath("value", true));
        } else if (key == "preservePhotography") {
            if (st.mountStatus != GAKU_STAGE_STATUS_LOADED || (!st.stageLightingReady && !st.roarLightingReady))
                failure = "当前舞台的灯光保护还未就绪。";
            else st.preservePhotography = params->BoolPath("value", st.preservePhotography);
        } else if (key == "muteSceneBgm") {
            st.muteSceneBgm = params->BoolPath("value", false);
            if (!st.muteSceneBgm) st.sceneBgmAutoOpened = false;
        } else if (key == "suppressOriginalColliders") {
            if (st.mountStatus != GAKU_STAGE_STATUS_LOADED || !st.originalBackgroundCollidersReady)
                failure = "当前摄影背景没有可隔离的碰撞体。";
            else st.suppressOriginalColliders = params->BoolPath("value", false);
        } else if (st.durationSeconds <= 0 || st.roarRunner.step != LiveBundleMountRunner::Step::Active || !params) failure = "当前舞台没有可编辑的原生时间轴。";
        else {
            if (key == "mute") st.roarMuted = params->BoolPath("value", false);
            else if (key == "loop") st.PlaybackLoop() = params->BoolPath("value", false);
            else if (key == "volume") {
                const auto gain = params->FloatPath("value", -1);
                if (std::isfinite(gain) && gain >= 0 && gain <= 1) st.roarVolume = gain;
                else failure = "歌曲音量须在 0 到 100% 之间。";
            } else if (key == "campusCartLight") {
                const auto* value = params->Find("value");
                if (!value || !value->IsBool() || !st.stageEquipment.SetCampusCartLightEnabled(value->boolValue))
                    failure = "当前演出没有可供对照的 Campus mode!! 花车灯。";
            } else if (key == "lightingGroup") {
                const int index = params->IntPath("track", -1);
                if (index < 0 || index >= NativeStageEquipment::Count ||
                    !(st.stageEquipment.Available() & (1u << index))) failure = "当前舞台没有该灯光组。";
                else if (params->BoolPath("value", true)) st.lightingGroups |= 1u << index;
                else st.lightingGroups &= ~(1u << index);
            } else if (key == "track") {
                const int index = params->IntPath("track", -1);
                if (index < 0 || index >= static_cast<int>(RoarTimeline::names.size()) ||
                    !(st.roarTimeline.AvailableTracks() & (1u << index))) failure = "未知的舞台轨道。";
                else {
                    const auto bit = 1u << index;
                    if (params->BoolPath("value", true)) st.roarTracks |= bit;
                    else st.roarTracks &= ~bit;
                }
            } else failure = "未知的舞台控制项。";
        }
    } else if (method == "stage.performance.set") {
        auto& st = State();
        std::lock_guard lock(st.mutex);
        const auto target = params ? params->StringPath("target", "") : std::string{};
        if (st.mountStatus != GAKU_STAGE_STATUS_LOADED) failure = "请先接入舞台。";
        else if (target=="cameraHeightCm" || target=="cameraMagnification" ||
                 target=="cameraFocusM" || target=="cameraBlur" || target=="cameraFineReset") {
            const auto* value=params->Find("value");
            if (!st.roarPerformance.CameraReady()) failure="当前舞台没有可调整的镜头。";
            else if (target=="cameraFineReset") st.roarPerformance.ResetCameraFine();
            else if (!value || !value->IsNumber() || !st.roarPerformance.SetCameraFine(target,value->AsDouble(NAN)))
                failure="镜头微调数值超出范围。";
        }
        else if (target=="endingCamera") {
            const auto* value=params->Find("index");
            const double index=value?value->AsDouble(NAN):NAN;
            if(!value || !value->IsNumber() || !(index>=0 && index<6) || std::floor(index)!=index ||
               !st.roarPerformance.SelectEndingCamera(int(index))) failure="当前结局没有这个机位。";
        }
        else if (target == "panorama") {
            const auto* value=params->Find("index");
            const double choice=value?value->AsDouble(NAN):NAN;
            if(!st.roarPerformance.CameraReady() || !value || !value->IsNumber() ||
               !(choice>=0 && choice<=8) || std::floor(choice)!=choice ||
               !st.roarPerformance.SelectPanorama(unsigned(choice)))
                failure="当前演出没有这个全景机位。";
        }
        else if (st.roarPerformance.EngineLive() && (target == "windComparisonMute" || target == "nativePhysicsClock")) {
            failure = "当前 Live 的风场和物理时钟由原引擎控制。";
        } else if (target == "windComparisonMute") {
            st.roarPerformance.MuteWindForComparison(params->BoolPath("enabled",false));
            st.roarActorSeekPending=true;
        } else if (target == "nativePhysicsClock") {
            st.roarPerformance.SetPlayerClock(params->BoolPath("enabled",true));
            st.roarActorSeekPending=true;
        } else if (target == "hifActor") {
            auto& clock = st.hifActor;
            const auto operation = params->StringPath("operation", "");
            const auto* value = params->Find("value");
            const double number = value ? value->AsDouble(NAN) : NAN;
            const double duration = st.performanceProfile.FloatPath("hifActorDuration", 0.f);
            const auto* marks = st.performanceProfile.Find("hifActorMarks");
            if (!st.roarPerformance.HifActorReady() || duration <= 0)
                failure = "H.I.F 角色动作轨尚未就绪。";
            else if (operation == "motion" && number >= 0 && number < 4 && std::floor(number) == number) {
                clock.motion = static_cast<int>(number);
                clock.changed = true;
            } else if (operation == "mark" && marks && number >= 0 && number < marks->Size() && std::floor(number) == number) {
                clock.mark = static_cast<int>(number);
                clock.changed = true;
            } else if (operation == "offset" && std::isfinite(number) && std::abs(number) <= 3600) {
                clock.offset = number;
                clock.changed |= clock.follow;
            } else if (operation == "follow" && value && value->IsBool()) {
                if (clock.follow != value->boolValue) {
                    clock.time = clock.sampled;
                    clock.follow = value->boolValue;
                    clock.playing = false;
                    clock.changed = true;
                }
            } else if (operation == "play" && !clock.follow && value && value->IsBool() &&
                       (!value->boolValue || st.performanceCast[0])) {
                if(value->boolValue && st.motionCapture.Offline())failure="请等待 Motion 离线导出结束。";
                else clock.playing = value->boolValue;
            } else if (operation == "seek" && !clock.follow && std::isfinite(number)) {
                clock.time = std::clamp(number, 0.0, duration - 0.0001);
                clock.changed = true;
            } else failure = "角色动作轨参数无效，或仍在跟随舞台。";
        }
        else if (target == "examMusic") {
            const auto* name=params->Find("version");
            if (!name || !name->IsString() || !st.SwitchExamMusic(name->AsString("")))
                failure="考试配乐不可用，请重新选择。";
        }
        else if (target == "vocalVersion") {
            const auto* version = params->Find("version");
            if (!version || !version->IsString() || !CanSwitchStageVocal(st.performanceAudioVersion, version->AsString("")) ||
                st.mountStatus != GAKU_STAGE_STATUS_LOADED ||
                st.sourceKind != GAKU_STAGE_SOURCE_NATIVE_LIVE ||
                st.roarRunner.step != LiveBundleMountRunner::Step::Active || st.performanceDuration <= 0.f) {
                failure = kVocalSwitchError;
            } else {
                st.automaticVocal = version->AsString("").empty();
                if (st.automaticVocal) st.autoVocalActor = true;
                st.pendingVocalActor = st.automaticVocal ? st.performanceCast[0] : 0;
                if (st.pendingVocalActor) {
                    st.requestedVocalVersion.reset();
                    st.cachedVocal.Cancel();
                    st.pendingVocal.reset();
                } else st.requestedVocalVersion = version->AsString("");
            }
        } else if (target == "virtualActorEffect") {
            const auto* enabled = params->Find("enabled");
            if (!enabled || !enabled->IsBool() || params->IntPath("slot", -1) != 1 ||
                !st.roarPerformance.VirtualActorEffectAvailable())
                failure = "当前 2 号位没有可切换的数码特效。";
            else st.roarPerformance.SetVirtualActorEffectEnabled(enabled->boolValue);
        } else if (target == "actorDropProp") {
            if (!st.roarPerformance.SelectActorDropProp(static_cast<size_t>(params->IntPath("slot", -1)),
                                                        params->StringPath("version", "")))
                failure = "当前角色位没有这个特殊掉落道具。";
        } else if (target == "modelScale") {
            // A drag event may reach the host after the selected actor changed.
            // Require an exact slot and animation instance, never a default.
            const auto number = [&](const char* field) {
                const auto* v = params->Find(field);
                return v && v->IsNumber() ? v->AsDouble(NAN) : double(NAN);
            };
            const double slot = number("slot"), actor = number("actor"), value = number("value");
            if (!(slot >= 0 && slot < nativeActorSlots && std::floor(slot) == slot) ||
                !actor || actor != st.performanceCast[static_cast<size_t>(slot)] ||
                !(value == 0 || (value >= 25 && value <= 400)) ||
                !st.roarPerformance.SetModelScale(static_cast<int>(slot),static_cast<int>(actor),static_cast<float>(value)))
                failure = "外部人物已切换或模型大小超出可调范围。";
        } else if (target == "actorProportion" || target == "stagePupils" || target == "freezePausedHead" ||
                   target == "actorProps" || target == "actorSweat" || target == "actorWind") {
            const auto* enabled = params->Find("enabled");
            const bool slotSpecified = params->Find("slot") != nullptr;
            const int slot = params->IntPath("slot", -1);
            if (!enabled || !enabled->IsBool()) failure = "人物微调开关需要布尔值。";
            else if (slotSpecified && (slot < 0 || slot >= static_cast<int>(nativeActorSlots) ||
                                       !st.roarPerformance.ActorSlotReady(static_cast<size_t>(slot))))
                failure = "当前舞台没有此预设角色槽。";
            else if (target == "actorWind") {
                if (!slotSpecified || !st.roarPerformance.ActorWindReady(slot)) failure = "当前角色位没有 Live 风场。";
                else if (st.roarPerformance.SetActorWind(slot,enabled->boolValue) && !st.roarPlaying)
                    st.roarActorSeekPending = true;
            }
            else if (target == "actorProportion") st.roarPerformance.SetActorProportionEnabled(enabled->boolValue, slot);
            else {
                auto& values = target == "stagePupils" ? st.performanceStagePupils :
                    target == "freezePausedHead" ? st.freezePausedHead :
                    target == "actorProps" ? st.actorPropsEnabled : st.actorSweatEnabled;
                if (slotSpecified) values[slot] = enabled->boolValue;
                else values.fill(enabled->boolValue);
            }
        } else if (target == "nativeCameraHeight") {
            const auto* enabled = params->Find("enabled");
            if (!enabled || !enabled->IsBool()) failure = "适配开关需要布尔值。";
            else st.roarPerformance.SetNativeCameraHeightEnabled(enabled->boolValue);
        } else if (target == "hideUnboundActors") {
            const auto* enabled = params->Find("enabled");
            if (!enabled || !enabled->IsBool()) failure = "隐藏未接管角色需要布尔值。";
            else st.hideUnboundActors = enabled->boolValue;
        } else if (target == "autoVocalActor") {
            const auto* enabled = params->Find("enabled");
            if (!enabled || !enabled->IsBool()) failure = "选人时切换音源需要布尔值。";
            else {
                st.pendingVocalActor = 0;
                st.autoVocalActor = enabled->boolValue;
            }
        } else if (target == "venueActor") {
            const int slot = params->IntPath("slot", -1);
            const int id = params->IntPath("actor", 0);
            if (!st.venueMarksActive || !st.roarPerformance.VenueMarksReady() ||
                slot < 0 || slot >= static_cast<int>(nativeActorSlots))
                failure = "当前舞台没有这个摄影站位。";
            else if (id && !st.roarPerformance.HasActor(id))
                failure = "该角色已不在当前摄影场景。";
            else {
                const auto old = std::find(st.performanceCast.begin(), st.performanceCast.end(), id);
                if (id && old != st.performanceCast.end() && old != st.performanceCast.begin() + slot)
                    std::swap(*old, st.performanceCast[slot]);
                else st.performanceCast[slot] = id;
            }
        } else if (target == "actor") {
            const int slot = params->IntPath("slot", -1);
            const int id = params->IntPath("actor", 0);
            if (slot < 0 || slot >= static_cast<int>(nativeActorSlots) || !st.roarPerformance.ActorSlotReady(static_cast<size_t>(slot)))
                failure = "当前舞台没有此预设角色槽。";
            else if (id && !st.roarPerformance.HasActor(id)) failure = "该角色已不在当前摄影场景。";
            else if (id && !st.roarPerformance.ActorRigAvailable(static_cast<size_t>(slot), id))
                failure = "此角色槽的换模动作包未就绪，保留当前绑定。";
            else {
                auto nextCast = st.performanceCast;
                const auto occupied = id ? std::find(nextCast.begin(), nextCast.end(), id) : nextCast.end();
                if (occupied != nextCast.end() && occupied != nextCast.begin() + slot) {
                    const auto otherSlot = static_cast<size_t>(occupied - nextCast.begin());
                    const int displaced = nextCast[slot];
                    if (!st.roarPerformance.ActorSlotReady(otherSlot) ||
                        (displaced && (!st.roarPerformance.HasActor(displaced) ||
                            !st.roarPerformance.ActorRigAvailable(otherSlot, displaced)))) {
                        failure = "当前角色无法绑定到对方角色位，已保留原绑定。";
                    } else {
                        *occupied = displaced;
                    }
                }
                nextCast[slot] = id;
                if (!failure && nextCast[0] != st.performanceCast[0]) {
                    st.pendingVocalActor = st.autoVocalActor ? nextCast[0] : 0;
                    if (st.pendingVocalActor) {
                        st.automaticVocal = true;
                        st.requestedVocalVersion.reset();
                        st.cachedVocal.Cancel();
                        st.pendingVocal.reset();
                    }
                }
                if (!failure) {
                    if (slot == 0) st.hifActor.autoCastPending = false;
                    st.liveCast.pending=false; // Explicit assignment, including clearing a slot.
                    st.performanceCast = nextCast;
                    st.requestMotionPose = id != 0 || (st.requestMotionPose && std::any_of(nextCast.begin(), nextCast.end(), [](int v){ return v != 0; }));
                    if (!nextCast[0]) st.hifActor.playing = false;
                    st.performanceError = nullptr;
                }
            }
        } else if (target == "actorFace") {
            const int slot = params->IntPath("slot", -1);
            const auto selected = params->StringPath("face", "");
            if (slot < 0 || slot >= static_cast<int>(nativeActorSlots) || !st.roarPerformance.SetFaceChoice(slot, {selected.begin(), selected.end()}))
                failure = "当前角色位没有该表情动作。";
            else {
                st.roarActorSeekPending = true;
                st.performanceError = nullptr;
            }
        } else if (target == "actorFirstEvaluation") {
            const int id = params->IntPath("actor", 0);
            const auto* bypass = params->Find("skip");
            const bool skip = bypass && bypass->IsBool() && bypass->boolValue;
            const float testDelta = params->FloatPath("value", 0.0f);
            if(skip || testDelta!=0.f) failure="首帧诊断只记录实际姿势，不支持覆盖物理步长或跳过作业。";
            else if(st.roarPlaying || st.timeSeconds>0.001001f || !st.roarPerformance.ArmFirstEvaluation(id))
                failure="首次求值诊断需要在第零秒附近暂停并选择有效角色。";
        } else if (target == "actorInitialResetComparison") {
            const int id = params->IntPath("actor", 0);
            const auto* skip = params->Find("skip");
            if (st.roarPlaying || st.timeSeconds != 0.f || !skip || !skip->IsBool() ||
                std::find(st.performanceCast.begin(), st.performanceCast.end(), id) != st.performanceCast.end() ||
                !st.roarPerformance.ArmInitialResetComparison(id, skip->boolValue))
                failure = "物理重置对照需要第零秒暂停、尚未绑定的 Actors 人物和跳过选项。";
        } else if (target == "actorRigDiagnostic") {
            const int slot = params->IntPath("slot", -1);
            const auto* authored = params->Find("authored");
            if (slot < 0 || slot >= static_cast<int>(nativeActorSlots) || !st.roarPerformance.ActorSlotReady(static_cast<size_t>(slot)) ||
                !authored || !authored->IsBool())
                failure = "骨链对照需要有效角色位和布尔值。";
            else if (st.roarPlaying) failure = "请暂停演出后切换骨链对照。";
            else {
                st.roarPerformance.SetActorRigDiagnostic(static_cast<size_t>(slot), authored->boolValue);
                st.roarActorSeekPending = true;
            }
        } else if (target == "placement") {
            const int slot = params->IntPath("slot", -1);
            if (slot < 0 || slot >= static_cast<int>(nativeActorSlots) || !st.roarPerformance.ActorHasRoot(st.performanceCast[slot]))
                failure = "请先为此角色位选择可调整站位的摄影人物。";
            else {
                auto next = st.performancePlacements[slot];
                bool valid = true;
                const auto field = [&](const char* name, float limit, float& output) {
                    if (const auto* value = params->Find(name)) {
                        const auto number = value->AsDouble(NAN);
                        if (!std::isfinite(number) || std::abs(number) > limit) valid = false;
                        else output = static_cast<float>(number);
                    }
                };
                if (params->BoolPath("reset", false)) next = {};
                field("x", 100, next.offset[0]);
                field("y", 100, next.offset[1]);
                field("z", 100, next.offset[2]);
                field("yaw", 360, next.yaw);
                if (const auto* follow = params->Find("followLayout")) {
                    if (!follow->IsBool()) valid = false;
                    else next.followLayout = follow->boolValue;
                }
                if (!valid) failure = "站位偏移须在 ±100 米以内，转向须在 ±360° 以内。";
                else st.performancePlacements[slot] = next;
            }
        } else if (target == "cameraDepthDeduplicate" || target == "cameraBokehBudget") {
            const auto* enabled = params->Find("enabled");
            if (!enabled || !enabled->IsBool()) failure = "景深性能对照需要布尔值。";
            else if (target == "cameraDepthDeduplicate") st.roarPerformance.SetDepthDeduplication(enabled->boolValue);
            else st.roarPerformance.SetBokehBudget(enabled->boolValue);
        } else if (target == "cameraZoom" || target == "cameraDepth" || target == "cameraLetterbox") {
            const auto* enabled = params->Find("enabled");
            if (!st.roarPerformance.CameraReady() || !enabled || !enabled->IsBool())
                failure = "当前舞台没有可设置的演出镜头。";
            else if (target == "cameraZoom") st.performanceLiveZoom = enabled->boolValue;
            else if (target == "cameraDepth") st.performanceLiveDepth = enabled->boolValue;
            else st.performanceLetterbox = enabled->boolValue;
        } else if (target == "camera") {
            const auto* enabled = params->Find("enabled");
            if (!st.roarPerformance.CameraReady() || !enabled || !enabled->IsBool())
                failure = "当前舞台没有可接管的演出镜头。";
            else {
                st.performanceCamera = enabled->boolValue;
                st.requestMotionCamera = enabled->boolValue;
                st.performanceError = nullptr;
            }
        } else failure = "未知的演出预设操作。";
    } else if (method == "stage.native.transport") {
        auto& st = State();
        std::lock_guard lock(st.mutex);
        if (st.roarBundle.empty() || st.durationSeconds <= 0 || st.roarRunner.step != LiveBundleMountRunner::Step::Active || !params || params->StringPath("stageId",st.activeStageId)!=st.activeStageId) {
            failure = "请先接入带原生时间轴的舞台。";
        } else if (st.prerender.Blocks()) {
            failure = "预渲染尚未完成，暂时无法控制播放。";
        } else {
            const auto operation = params->StringPath("operation", "");
            if (operation == "play") {
                const bool requested = params->BoolPath("value", false);
                if(requested && st.motionCapture.Offline())failure="请等待 Motion 离线导出结束。";
                else SetNativePlaying(st,requested);
            } else if (operation == "seekMusic") {
                const auto seconds=params->FloatPath("seconds",-1);
                const auto length=st.examAudio.Active()==st.examMusic ? st.examAudio.Duration() : 0.;
                if (length>0 && std::isfinite(seconds) && seconds>=0 &&
                    params->StringPath("examMusic",st.examMusic)==st.examMusic) {
                    st.pendingMusicSeek=std::min<double>(seconds,length-1.0/48000);
                    st.audioStatusPosition=st.pendingMusicSeek;
                    st.musicEndHeld=false;
                } else failure="考试配乐不可用或已切换。";
            } else if (operation == "seek") {
                const auto seconds = params->FloatPath("seconds", -1);
                if (std::isfinite(seconds) && seconds >= 0) {
                    const auto maximum = HoldLiveEnding(st) && !st.PlaybackLoop()
                        ? LastLiveFrame(st.durationSeconds) : st.durationSeconds;
                    const auto targetTime = std::min(seconds, maximum);
                    if(params->BoolPath("pause",false)) st.roarPlaying=false;
                    st.roarEndHeld = false;
                    st.roarActorSeekPending |= st.timeSeconds != targetTime;
                    st.movie.Interrupt(true);
                    st.timeSeconds = targetTime;
                    st.roarSeekPending = true;
                }
                else failure = "播放位置无效。";
            } else failure = "未知的舞台时间轴操作。";
        }
    } else if (method == "stage.external.playPackage") {
        auto& packages=State().packages;
        auto id=params?params->StringPath("fileName",""):"";
        const bool isMeni=id==meni::bundle;
        auto resolved=isMeni?ResolveBundleFullPath(id):packages.Resolve(id);
        auto manifest=packages.Asset(id,"stage.json");
        Value config;
        std::string error;
        auto tracks=std::make_unique<external::Tracks>();
        if(resolved.empty() || manifest.empty() || !GakuMotion::jsonlite::ParseFile(external::MotionPathToUtf8(manifest),config,error)
           || config.IntPath("version",0)!=1 || config.StringPath("scene","")!=(isMeni?"Scenes/"+id:id.substr(id.find('/')+1)))
            failure="演出清单无效或场景不匹配。";
        else if(auto native=config.StringPath("performance.nativeProfile","");!native.empty()){
            if(!native.starts_with("Timelines/") || !native.ends_with(".performance.json") ||
                !MountNativeStageVersion(id.c_str(),{},id,resolved,native)) failure="无法载入包内演出配置、时间轴或配套音频。";
        }
        else if(!config.Find("performance") || !tracks->Load(packages,id,*config.Find("performance")) ||
            (!tracks->director && tracks->duration<=0)) failure="演出轨道缺失、格式无效或超出支持范围。";
        else if(!MountResolvedExternalBundle(id.c_str(),resolved,true,isMeni,std::move(tracks),true))
            failure="无法载入外部演出。";
    } else if(method=="stage.external.materials" || method=="stage.external.materialStatus"){
        auto& st=State();
        std::lock_guard lock(st.mutex);
        auto& layers=st.show.reflections;
        if(!params || st.sourceKind!=GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE ||
           st.mountStatus!=GAKU_STAGE_STATUS_LOADED || params->StringPath("stageId","")!=st.activeStageId)
            failure="舞台已切换，请重新打开材质面板。";
        else if(method=="stage.external.materials" && (params->Find("index") || params->Find("reset")) && !layers.Edit(*params))
            failure="材质目标或反光来源已失效。";
        if(!failure)result=layers.Json();
    } else if(method=="stage.external.lighting"){
        auto& st=State();
        std::lock_guard lock(st.mutex);
        auto& lighting=st.show.lighting;
        if((st.sourceKind!=GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE && st.externalProfileId.empty()) ||
           st.mountStatus!=GAKU_STAGE_STATUS_LOADED || (params && params->StringPath("stageId",st.activeStageId)!=st.activeStageId))
            failure="舞台已切换，请重新载入编排。";
        else if(params && params->BoolPath("reset",false)) st.show.ResetLighting();
        else if(params && params->Find("settings") && !lighting.Load(*params->Find("settings"),st.show.frameLimit)) failure="请检查灯光强度、角度与关键帧顺序。";
        if(!failure) result=lighting.Json();
    } else if(method=="stage.external.cues"){
        auto& st=State();
        std::lock_guard lock(st.mutex);
        if((st.sourceKind!=GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE && st.externalProfileId.empty()) ||
           st.mountStatus!=GAKU_STAGE_STATUS_LOADED || (params && params->StringPath("stageId",st.activeStageId)!=st.activeStageId))
            failure="舞台已切换，请重新载入编排。";
        else if(params && (params->Find("cues") || params->Find("visibility") || params->Find("reset") || params->Find("cancel"))
                && !st.show.EditTimeline(*params)) failure="请检查显隐区间、道具和帧号，同一道具的片段不能重叠。";
        if(!failure) result=st.show.CueJson();
    } else if (method == "stage.external.tracks") {
        auto& st=State();
        std::string id;
        {std::lock_guard lock(st.mutex); id=st.activeStageId;}
        auto next=std::make_unique<external::Tracks>();
        if(!params || params->StringPath("stageId",id)!=id || !next->Load(st.packages,id,*params) || next->director) failure="所选动作、相机或音频无效。";
        else {
            std::lock_guard lock(st.mutex);
            if(st.sourceKind!=GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE || st.mountStatus!=GAKU_STAGE_STATUS_LOADED || st.activeStageId!=id)
                failure="舞台已切换，请重新选择。";
            else {
                if(auto& preset=st.show.tracks){
                    next->formation=preset->formation;
                    next->sceneForces=preset->sceneForces;
                    next->absolute=preset->absolute;
                    next->anchorOffset=preset->anchorOffset;
                    next->yaw=preset->yaw;
                    if(!params->Find("placements") && (preset->authoredLayout || preset->absolute)){
                        next->autoLayout=false;
                        next->authoredLayout=preset->authoredLayout;
                        next->offsets=preset->offsets;
                        next->headings=preset->headings;
                    }
                }
                st.show.tracks=std::move(next);
                st.show.changed=true;
                st.show.issue.clear();
                const bool keep=params->BoolPath("keepPosition",false) && !st.meniFollow;
                st.meniFollow=false;
                st.durationSeconds=std::max({st.useMeniGeometry?meni::duration:0.f,st.show.tracks->duration,st.show.directorDuration});
                if(!st.useMeniGeometry) st.durationSeconds=std::max({st.durationSeconds,st.show.customDuration,st.show.RequiredSeconds()});
                st.show.SetDuration(st.durationSeconds);
                st.timeSeconds=keep?std::min(st.timeSeconds,st.durationSeconds):0.f;
                st.meniPlaying=keep && st.meniPlaying && st.timeSeconds<st.durationSeconds;
                st.show.seek=true;
            }
        }
    } else if (method == "stage.meni.transport" || method=="stage.external.transport") {
        auto& st = State();
        std::lock_guard lock(st.mutex);
        if (st.sourceKind!=GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE || st.mountStatus != GAKU_STAGE_STATUS_LOADED || !params || params->StringPath("stageId",st.activeStageId)!=st.activeStageId) {
            failure = "请先接入外部舞台。";
        } else {
            const auto operation = params->StringPath("operation", "");
            if(operation=="duration" && !st.useMeniGeometry){
                const float seconds=params->FloatPath("seconds",0);
                if(!std::isfinite(seconds) || seconds<1 || seconds>86400 || seconds<st.show.RequiredSeconds() ||
                    seconds<st.show.directorDuration || (st.show.tracks && seconds<st.show.tracks->duration))
                    failure="时长必须覆盖现有轨道和编排，范围为 1–86400 秒。";
                else {
                    st.show.customDuration=st.durationSeconds=seconds; st.show.SetDuration(seconds);
                    st.timeSeconds=std::min(st.timeSeconds,seconds);
                    st.show.seek=true;
                }
            } else if (operation == "follow" && st.useMeniGeometry) {
                st.show.issue.clear();
                st.meniFollow = params->BoolPath("value", false);
                if(st.meniFollow){ st.show.tracks.reset(); st.show.changed=true; }
                st.meniPlaying = false;
            } else if (operation == "cast") {
                if(st.meniFollow || !st.show.tracks || !st.show.SetCast(*params))
                    failure="无法分配人物，请检查演出、场景人物及重复选择。";
            } else if (operation == "effects") {
                auto& show=st.show;
                show.lipStrength=std::clamp(params->IntPath("lipStrength",show.lipStrength),0,200);
                show.lipOffsetMs=std::clamp(params->IntPath("lipOffsetMs",show.lipOffsetMs),-500,500);
                show.shadowLength=std::clamp(params->IntPath("shadowLength",show.shadowLength),0,250);
                show.shadowAngle=std::clamp(params->IntPath("shadowAngle",show.shadowAngle),-180,180);
                show.shadowDensity=std::clamp(params->IntPath("shadowDensity",show.shadowDensity),0,150);
                show.shadowHeight=std::clamp(params->IntPath("shadowHeight",show.shadowHeight),-100,100);
                show.beamStrength=std::clamp(params->IntPath("beamStrength",show.beamStrength),0,200);
                show.lighting.ambient=std::clamp(params->IntPath("ambient",show.lighting.ambient),0,200);
                show.gain=std::clamp(params->IntPath("gain",show.gain),0,100);
                show.ground=params->BoolPath("ground",show.ground);
                show.first=params->BoolPath("first",show.first);
                show.second=params->BoolPath("second",show.second);
                show.props=params->BoolPath("props",show.props);
                show.suppressCostumeShadow=params->BoolPath("suppressCostumeShadow",show.suppressCostumeShadow);
                st.contactShadowsEnabled=params->BoolPath("shadows",st.contactShadowsEnabled);
                st.shadowSize=std::clamp(params->FloatPath("size",st.shadowSize),.1f,3.f);
            } else if (operation == "place") {
                st.show.seek=true;
                st.meniPlacement = {std::clamp(params->IntPath("x", 0), -2000, 2000),
                    std::clamp(params->IntPath("y", 0), -2000, 2000),
                    std::clamp(params->IntPath("z", 0), -2000, 2000),
                    std::clamp(params->IntPath("yaw", 0), -180, 180)};
            } else if (operation == "grade") {
                st.show.lighting.grade = params->BoolPath("value", false);
                st.show.lighting.color = std::clamp(params->IntPath("color", st.show.lighting.color), 0, 0xffffff);
                st.show.lighting.strength = std::clamp(params->IntPath("strength", st.show.lighting.strength), 0, 200);
            } else if (st.meniFollow) failure = "请在 Motion 中控制播放，或关闭跟随动作。";
            else if (operation == "play") {
                if(params->BoolPath("value",false) && st.motionCapture.Offline())failure="请等待 Motion 离线导出结束。";
                else SetExternalPlaying(st,params->BoolPath("value",false));
            } else if (operation == "seek") {
                const float seconds = params->FloatPath("seconds", -1.0f);
                if (std::isfinite(seconds) && seconds >= 0.0f) {
                    if(params->BoolPath("pause",false)) st.meniPlaying=false;
                    st.timeSeconds = std::min(seconds, st.durationSeconds);
                    st.show.seek=true;
                }
                else failure = "播放位置无效。";
            } else failure = "未知的舞台时间轴操作。";
        }
    } else if (method == "stage.mountMeniGeometry") {
        if (!MountExternalBundle(meni::bundle, true, true)) failure = "找不到 Meni 原舞台包。";
    } else if (method == "stage.mountExternal") {
        failure = MountCatalogBundle(params ? params->StringPath("fileName", "") : "");
    } else if (method == "stage.unmount") {
        UnmountStageImpl();
    } else if (method != "stage.status") {
        failure = "未知的 Stage 操作。";
    }
    GakuStageStatusSnapshot snapshot{};
    GetStatusImpl(&snapshot);
    std::string reply = "{\"v\":1,\"type\":\"response\",\"id\":" + std::to_string(requestId);
    if (failure) reply += std::string(",\"ok\":false,\"error\":{\"code\":\"unavailable\",\"message\":\"") + failure + "\"}}";
    else if (!result.empty()) reply += ",\"ok\":true,\"result\":" + result + "}";
    else {
        auto& st = State();
        std::lock_guard lock(st.mutex);
        if(method=="stage.status" && params) st.coverUpdates.Want(params->Find("coverKeys"));
        const auto* coverIndex = method=="stage.status" && params && params->BoolPath("coverIndex",false)
            ? st.coverUpdates.LocalIndex(st.resourceVersion) : nullptr;
        const auto downloadPercent = std::max(st.runner.DownloadPercent(), st.roarRunner.DownloadPercent());
        using MountStep = LiveBundleMountRunner::Step;
        const auto& cacheRunner = st.roarRunner.step == MountStep::CheckingCache ||
            st.roarRunner.step == MountStep::Downloading ? st.roarRunner : st.runner;
        const bool checkingOcto = cacheRunner.step == MountStep::CheckingCache;
        const auto cacheScan = checkingOcto ? cacheRunner.cacheProgress : nullptr;
        const std::string mountRepair = st.runner.repairStarted || st.roarRunner.repairStarted
            ? st.cacheRepair.Status()
            : "null";
        std::string performers = "[";
        bool firstPerformer = true;
        const auto* subtitles = st.performanceProfile.Find("subtitleCues");
        const bool subtitlesReady = subtitles && subtitles->IsArray() && subtitles->Size();
        const auto currentSubtitle = st.mountStatus == GAKU_STAGE_STATUS_LOADED ? SubtitleAt(st) : std::string{};
        for (const auto& actor : st.roarPerformance.Actors()) {
            if (!firstPerformer) performers += ',';
            firstPerformer = false;
            const auto name = std::filesystem::path(actor.label).u8string();
            performers += R"({"id":)" + std::to_string(actor.id) + R"(,"label":)" +
                ExternalPackages::JsonString(std::string(name.begin(), name.end())) +
                R"(,"actorsAdded":)" + (actor.actorsAdded ? "true" : "false") +
                R"(,"leftEyeMapped":)" + ((actor.eyeBoneMask & 1u) ? "true" : "false") +
                R"(,"rightEyeMapped":)" + ((actor.eyeBoneMask & 2u) ? "true" : "false") + "}";
        }
        performers += ']';
        const auto& movies = st.roarPerformance.BackgroundMovies();
        std::string backgroundMovies = "[";
        for (const auto& movie : movies.Players()) {
            if (backgroundMovies.size() > 1) backgroundMovies += ',';
            backgroundMovies += R"({"name":)" + ExternalPackages::JsonString(movie.name) +
                R"(,"visible":)" + (movie.visible ? "true" : "false") +
                R"(,"textureBound":)" + (movie.textureBound ? "true" : "false") +
                R"(,"nativeClipActive":)" + (movie.nativeClipActive ? "true" : "false") +
                R"(,"fileBound":)" + (movie.fileBound ? "true" : "false") +
                R"(,"decoderStatus":)" + std::to_string(movie.decoderStatus) +
                R"(,"prepareRequested":)" + (movie.prepareRequested ? "true" : "false") +
                R"(,"movieInfoReady":)" + (movie.movieInfoReady ? "true" : "false") +
                R"(,"frame":)" + std::to_string(movie.frame) + "}";
        }
        backgroundMovies += ']';
        std::string backgroundViewport = "[";
        for (const float edge : st.roarPerformance.BackgroundViewport()) {
            if (backgroundViewport.size() > 1) backgroundViewport += ',';
            backgroundViewport += std::to_string(edge);
        }
        backgroundViewport += ']';
        std::string placements = "[";
        std::string actorFineTuning = "[";
        for (size_t slot = 0; slot < st.performancePlacements.size(); ++slot) {
            if (slot) {
                placements += ',';
                actorFineTuning += ',';
            }
            actorFineTuning += R"({"proportion":)" + st.roarPerformance.ActorProportionStatus(static_cast<int>(slot)) +
                R"(,"modelScale":)" + st.roarPerformance.ModelScaleStatus(static_cast<int>(slot)) +
                R"(,"stagePupils":)" + (st.performanceStagePupils[slot] ? "true" : "false") +
                R"(,"freezePausedHead":)" + (st.freezePausedHead[slot] ? "true" : "false") +
                R"(,"actorPropsReady":)" + (st.roarPerformance.ActorPropsReady(slot) ? "true" : "false") +
                R"(,"actorPropsEnabled":)" + (st.actorPropsEnabled[slot] ? "true" : "false") +
                R"(,"actorWindReady":)" + (st.roarPerformance.ActorWindReady(slot) ? "true" : "false") +
                R"(,"actorWindEnabled":)" + (st.roarPerformance.ActorWindEnabled(slot) ? "true" : "false") +
                R"(,"actorDropProp":)" + st.roarPerformance.ActorDropPropState(slot) +
                R"(,"actorSweatValue":)" + std::to_string(st.roarPerformance.ActorSweatValue(slot)) +
                R"(,"actorSweatNativeOverrides":)" + std::to_string(st.roarPerformance.ActorSweatOverrides(slot)) +
                R"(,"actorSweatReady":)" + (st.roarPerformance.ActorSweatReady(slot) ? "true" : "false") +
                R"(,"actorSweatEnabled":)" + (st.actorSweatEnabled[slot] ? "true" : "false") + "}";
            const auto& v = st.performancePlacements[slot];
            placements += R"({"ready":)" +
                std::string(st.roarPerformance.ActorHasRoot(st.performanceCast[slot]) ? "true" : "false") +
                R"(,"hasLayout":)" + (st.roarPerformance.HasLayout(slot) ? "true" : "false") +
                R"(,"followLayout":)" + (v.followLayout ? "true" : "false") +
                R"(,"x":)" + std::to_string(v.offset[0]) + R"(,"y":)" + std::to_string(v.offset[1]) +
                R"(,"z":)" + std::to_string(v.offset[2]) + R"(,"yaw":)" + std::to_string(v.yaw) + "}";
        }
        placements += ']';
        actorFineTuning += ']';
        reply += ",\"ok\":true,\"result\":{\"mountStatus\":" + std::to_string(snapshot.mountStatus) +
            R"(,"outsidePhotography":)" + (st.outsidePhotography ? "true" : "false") +
            ",\"downloadPercent\":" + std::to_string(downloadPercent) +
            ",\"checkingOctoCache\":" + (checkingOcto ? "true" : "false") +
            ",\"searchingOctoCache\":" + (cacheScan && cacheScan->searching ? "true" : "false") +
            ",\"octoEntriesScanned\":" + std::to_string(cacheScan ? cacheScan->scanned.load() : 0) +
            ",\"octoDependenciesChecked\":" + std::to_string(cacheScan ? cacheScan->checked.load() : 0) +
            ",\"mountOctoRepair\":" + mountRepair +
            ",\"sourceKind\":" + std::to_string(snapshot.sourceKind) +
            ",\"activeStageId\":" + ExternalPackages::JsonString(st.activeStageId) +
            R"(,"actorRuntime":)" + st.roarPerformance.ActorRuntimeReport() +
            R"(,"liveBackground":)" + st.liveBackground.Status() +
            R"(,"liveShadows":)" + st.liveShadows.Status() +
            ",\"externalProfile\":" + ExternalPackages::JsonString(st.externalProfileId) +
            ",\"external\":" + ((st.sourceKind==GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE||!st.externalProfileId.empty())?st.show.Status(st.contactShadowsEnabled,st.shadowSize):"null") +
            ",\"meniPlacement\":[" + std::to_string(st.meniPlacement[0]) + "," + std::to_string(st.meniPlacement[1]) +
                "," + std::to_string(st.meniPlacement[2]) + "," + std::to_string(st.meniPlacement[3]) + "]" +
            ",\"meniFollow\":" + (st.useMeniGeometry && st.meniFollow ? "true" : "false") +
            ",\"meniMotion\":" + (st.meniMotion ? "true" : "false") +
            ",\"meniGrade\":" + (st.show.lighting.grade ? "true" : "false") +
            ",\"meniColor\":" + std::to_string(st.show.lighting.color) +
            ",\"meniStrength\":" + std::to_string(st.show.lighting.strength) +
            ",\"meniMaterials\":" + std::to_string(st.stageLighting.GradeCount()) +
            ",\"meni\":" + (st.useMeniGeometry ? "true" : "false") +
            ",\"ownsPhotographyBackground\":" + (st.ownsPhotographyBackground.load() ? "true" : "false") +
            ",\"photographyBlockReason\":" + ExternalPackages::JsonString(st.photographyBlockReason) +
            ",\"waitingForMotionBackground\":" + (st.motionHandoffStarted ? "true" : "false") +
            ",\"playing\":" + (st.meniPlaying || st.roarPlaying ? "true" : "false") +
            ",\"finalFrameHeld\":" + (st.roarEndHeld ? "true" : "false") +
            ",\"nativeTimeline\":" + (snapshot.sourceKind == GAKU_STAGE_SOURCE_NATIVE_LIVE && snapshot.durationSeconds > 0 ? "true" : "false") +
            ",\"photographyLightingReady\":" + ((st.stageLightingReady || st.roarLightingReady) ? "true" : "false") +
            ",\"timelinePreparation\":true,\"pluginVersion\":" + ExternalPackages::JsonString(kPluginVersion) +
            ",\"preservePhotography\":" + (st.preservePhotography ? "true" : "false") +
            ",\"muteSceneBgm\":" + (st.muteSceneBgm ? "true" : "false") +
            ",\"sceneBgmTakenOver\":" + (st.sceneBgm.TakenOverFromOther() ? "true" : "false") +
            ",\"originalEnvironmentLightingReady\":" + (st.originalEnvironmentLightingReady ? "true" : "false") +
            ",\"originalEnvironmentLightComponents\":" + std::to_string(st.originalEnvironmentLighting.ComponentCount()) +
            ",\"originalEnvironmentLightsStillEnabled\":" + std::to_string(st.originalEnvironmentLighting.EnabledAfterIsolation()) +
            ",\"originalActorLightingReady\":" + (st.originalActorLighting.HasTargets() ? "true" : "false") +
            ",\"originalActorLightVolumes\":" + std::to_string(st.originalActorLighting.ComponentCount()) +
            ",\"originalActorLightVolumesStillEnabled\":" + std::to_string(st.originalActorLighting.EnabledAfterIsolation()) +
            ",\"audioReady\":" + ((st.examAudio.Ready() || st.roarAudio.Ready()) ? "true" : "false") +
            ",\"audioNative\":" + ((st.examAudio.Ready() || st.roarAudio.Native()) ? "true" : "false") +
            ",\"audioRunning\":" + ((st.examAudio.Running() || st.roarAudio.Running()) ? "true" : "false") +
            ",\"audioTime\":" + std::to_string((st.examAudio.Ready() || st.roarAudio.Ready()) ? st.audioStatusPosition : 0.0) +
            R"(,"examMusicDuration":)" + std::to_string(st.examAudio.Duration()) +
            R"(,"examMusicPending":)" + (st.examAudio.Pending()?"true":"false") +
            R"(,"examMusicFailed":)" + (st.examAudio.Failed()?"true":"false") +
            R"(,"examMusicActive":)" + ExternalPackages::JsonString(std::string(st.examAudio.Active())) +
            R"(,"venueAudio":)" + (st.performanceProfile.BoolPath("venueAudio", false) ? "true" : "false") +
            ",\"muted\":" + (st.roarMuted ? "true" : "false") +
            ",\"loop\":" + (st.PlaybackLoop() ? "true" : "false") +
            ",\"volume\":" + std::to_string(st.roarVolume) +
            ",\"enabledTracks\":" + std::to_string(st.roarTracks) +
            ",\"suppressedTracks\":" + std::to_string(st.preservePhotography ? kPhotographySuppressedTracks : 0) +
            ",\"follow\":" + (snapshot.followMotionClock ? "true" : "false") +
            ",\"time\":" + std::to_string(snapshot.timeSeconds) +
            ",\"duration\":" + std::to_string(snapshot.durationSeconds) +
            R"(,"venueMarksReady":)" + (st.venueMarksActive && st.roarPerformance.VenueMarksReady() ? "true" : "false") +
            R"(,"hifActor":{"ready":)" + (st.roarPerformance.HifActorReady() ? "true" : "false") +
            R"(,"motion":)" + std::to_string(st.hifActor.motion) +
            R"(,"mark":)" + std::to_string(st.hifActor.mark) +
            R"(,"markCount":)" + std::to_string(st.performanceProfile.Find("hifActorMarks")
                ? st.performanceProfile.Find("hifActorMarks")->Size() : 0) +
            R"(,"follow":)" + (st.hifActor.follow ? "true" : "false") +
            R"(,"playing":)" + (st.hifActor.playing ? "true" : "false") +
            R"(,"time":)" + std::to_string(st.hifActor.sampled) +
            R"(,"offset":)" + std::to_string(st.hifActor.offset) +
            R"(,"duration":)" + std::to_string(st.performanceProfile.FloatPath("hifActorDuration", 0.f)) + "}" +
            R"(,"sweatParticleSources":)" + std::to_string(st.roarPerformance.SweatParticleSources()) +
            R"(,"sweatParticleSourcesFollowing":)" + std::to_string(st.roarPerformance.SweatParticleSourcesFollowing()) +
            R"(,"actorSweatValue":)" + std::to_string(st.roarPerformance.ActorSweatValue()) +
            R"(,"actorSweatReady":)" + (st.roarPerformance.ActorSweatReady() ? "true" : "false") +
            R"(,"actorSweatEnabled":)" + (st.actorSweatEnabled[0] ? "true" : "false") +
            R"(,"actorPropsReady":)" + std::to_string(st.roarPerformance.ActorPropsReady()) +
            R"(,"actorMotionVariantsActive":)" + std::to_string(st.roarPerformance.ActorMotionVariantsActive()) +
            R"(,"suspendedSceneDrivers":)" + st.roarPerformance.SceneDriverStatus() +
            R"(,"sceneFaceOwnership":)" + st.roarPerformance.SceneFaceOwnershipStatus() +
            R"(,"actorLiveFaceWeights":)" + std::to_string(st.roarPerformance.LiveFaceWeightCount()) +
            R"(,"actorFaceOptions":)" + FaceOptionsJson(st.roarPerformance) +
            R"(,"performanceVersion":)" + ExternalPackages::JsonString(st.performanceAudioVersion) +
            R"(,"performanceSinger":)" + ExternalPackages::JsonString(st.performanceSinger) +
            R"(,"vocalFadeMix":1,"vocalCutScheduled":)" + std::string(st.vocalCut.boundary ? "true" : "false") +
            R"(,"examMusic":)"+ExternalPackages::JsonString(st.ExamActorTrack() ? st.examMusic : std::string{})+
            R"(,"vocalSwitchPending":)" + ((st.requestedVocalVersion || st.pendingVocal || st.vocalCut.Active()) ? "true" : "false") +
            R"(,"cameraFine":)" + st.roarPerformance.CameraFineJson() +
            R"(,"cameraHeightPoseSamples":)" + st.roarPerformance.CameraHeightPoseSamples() +
            R"(,"actorProportion":)" + st.roarPerformance.ActorProportionStatus() +
            R"(,"actorFineTuning":)" + actorFineTuning +
            R"(,"nativeCameraHeightEnabled":)" + (st.roarPerformance.NativeCameraHeightEnabled() ? "true" : "false") +
            R"(,"automaticVocal":)" + (st.automaticVocal ? "true" : "false") +
            R"(,"autoVocalActor":)" + (st.autoVocalActor ? "true" : "false") +
            R"(,"hideUnboundActors":)" + (st.hideUnboundActors ? "true" : "false") +
            R"(,"motionActorVisibility":)" + (st.motionActorVisibility ? "true" : "false") +
            R"(,"masterTrackMask":)" + std::to_string(st.roarTimeline.MasterTracks()) +
            R"(,"masterAudienceMask":)" + std::to_string(st.roarTimeline.MasterAudience()) +
            R"(,"audienceDirectors":)" + std::to_string(st.roarTimeline.AudienceDirectors()) +
            R"(,"audienceSampled":)" + std::to_string(st.roarTimeline.AudienceSampled()) +
            R"(,"audienceFailed":)" + std::to_string(st.roarTimeline.AudienceFailed()) +
            R"(,"actorPropsFailed":)" + std::to_string(st.roarPerformance.ActorPropsFailed()) +
            R"(,"actorPropsSampled":)" + std::to_string(st.roarPerformance.ActorPropsSampled()) +
            R"(,"actorPropsStatus":)" + ExternalPackages::JsonString(st.roarPerformance.ActorPropsStatus()) +
            R"(,"suitcaseScale":)" + std::to_string(st.roarPerformance.SuitcaseScale()) +
            R"(,"actorPropLeftHandDistance":)" + std::to_string(st.roarPerformance.ActorPropLeftHandDistance()) +
            R"(,"actorPropsEnabled":)" + (st.actorPropsEnabled[0] ? "true" : "false") +
            R"(,"actorRigDiagnostic":[)" + (st.roarPerformance.ActorRigDiagnostic(0) ? "true" : "false") + "," +
            (st.roarPerformance.ActorRigDiagnostic(1) ? "true" : "false") + "]" +
            R"(,"actorPhysicsHandoff":[)" + ExternalPackages::JsonString(st.roarPerformance.ActorPhysicsHandoffStatus(0)) + "," +
                ExternalPackages::JsonString(st.roarPerformance.ActorPhysicsHandoffStatus(1)) + "," +
                ExternalPackages::JsonString(st.roarPerformance.ActorPhysicsHandoffStatus(2)) + "]" +
            R"(,"liveBinder":)"+ExternalPackages::JsonString(st.liveBinder.Status())+
            R"(,"actorPhysicsDrivers":[)" + ExternalPackages::JsonString(st.roarPerformance.ActorPhysicsDriver(0)) + "," +
                ExternalPackages::JsonString(st.roarPerformance.ActorPhysicsDriver(1)) + "," +
                ExternalPackages::JsonString(st.roarPerformance.ActorPhysicsDriver(2)) + "]" +
            R"(,"actorRigMotions":[)" + ExternalPackages::JsonString(st.roarPerformance.ActorRigMotionStatus(0)) + "," +
                ExternalPackages::JsonString(st.roarPerformance.ActorRigMotionStatus(1)) + "]" +
            R"(,"actorRigMotionDetails":[)" + ExternalPackages::JsonString(st.roarPerformance.ActorRigMotionDetail(0)) + "," +
                ExternalPackages::JsonString(st.roarPerformance.ActorRigMotionDetail(1)) + "]" +
            R"(,"freezePausedHead":)" + (st.freezePausedHead[0] ? "true" : "false") +
            R"(,"stagePupils":)" + (st.performanceStagePupils[0] ? "true" : "false") +
            R"(,"pupilLateWrites":)" + std::to_string(st.roarPerformance.PupilLateWrites()) +
            R"(,"pupilMaxLateDegrees":)" + std::to_string(st.roarPerformance.PupilMaxLateDegrees()) +
            R"(,"pausedHeadsHeld":)" + std::to_string(st.roarPerformance.PausedHeadsHeld()) +
            R"(,"actorEyeHandoffs":)" + std::to_string(st.roarPerformance.ActorEyeHandoffs()) +
            R"(,"actorPhotographyGazeHandoffs":)" + std::to_string(st.roarPerformance.ActorPhotographyGazeHandoffs()) +
            R"(,"nativeAutoCast":)" + (st.liveCast.managed && st.roarPerformance.EngineLive() ? "true" : "false") +
            R"(,"actorPresetReady":)" + (st.roarPerformance.ActorReady() &&
                !(st.liveCast.pending && st.roarPerformance.EngineLive() && !st.motionOwnsActorPose) ? "true" : "false") +
            R"(,"performanceActorSlots":[)" + (st.roarPerformance.ActorSlotReady(0) ? "true" : "false") +
            "," + (st.roarPerformance.ActorSlotReady(1) ? "true" : "false") + "," +
            (st.roarPerformance.ActorSlotReady(2) ? "true" : "false") + "]" +
            R"(,"availableStageTracks":)" + std::to_string(st.roarTimeline.AvailableTracks()) +
            R"(,"failedStageTracks":)" + std::to_string(st.roarTimeline.FailedTracks()) +
            R"(,"cameraPresetReady":)" + (st.roarPerformance.CameraReady() ? "true" : "false") +
            R"(,"presetCameraRequested":)" + (st.WantsPresetCamera() ? "true" : "false") +
            R"(,"presetCameraSuspended":)" + (st.presetCameraSuspended ? "true" : "false") +
            R"(,"presetCameraUseLiveZoom":)" + (st.performanceLiveZoom ? "true" : "false") +
            R"(,"presetCameraUseLiveDepth":)" + (st.performanceLiveDepth ? "true" : "false") +
            R"(,"presetCameraLetterboxRequested":)" + (st.performanceLetterbox ? "true" : "false") +
            R"(,"presetCameraLetterboxActive":)" + (st.roarPerformance.LetterboxActive() ? "true" : "false") +
            R"(,"presetCameraLetterboxStatus":)" + ExternalPackages::JsonString(st.roarPerformance.LetterboxStatus()) +
            R"(,"presetCameraLetterboxParent":)" + ExternalPackages::JsonString(st.roarPerformance.LetterboxParent()) +
            R"(,"presetCameraLetterboxNativeSurfaces":)" + std::to_string(st.roarPerformance.LetterboxNativeSurfaces()) +
            R"(,"presetCameraNativeFilmGate":)" + (st.roarPerformance.NativeFilmGate() ? "true" : "false") +
            R"(,"presetCameraPoseSource":)" + ExternalPackages::JsonString(st.roarPerformance.PresetCameraPoseSource()) +
            R"(,"presetCameraLensSource":)" + ExternalPackages::JsonString(st.roarPerformance.PresetLensSource()) +
            R"(,"presetCameraFocalLength":)" + std::to_string(st.roarPerformance.PresetFocalLength()) +
            R"(,"presetCameraDisplayAspect":)" + std::to_string(st.roarPerformance.PresetDisplayAspect()) +
            R"(,"presetCameraNativeWideAspect":)" + std::to_string(st.roarPerformance.PresetNativeWideAspect()) +
            R"(,"presetCameraVerticalMagnification":)" + std::to_string(st.roarPerformance.PresetVerticalMagnification()) +
            R"(,"presetCameraHorizontalMagnification":)" + std::to_string(st.roarPerformance.PresetHorizontalMagnification()) +
            R"(,"presetCameraActive":)" + (st.roarPerformance.CameraActive() ? "true" : "false") +
            R"(,"stageCameraOutput":)" + (st.roarPerformance.StageCameraOutput() ? "true" : "false") +
            R"(,"frameRate":)" + st.frameRate.Status() +
            R"(,"gameRunId":")" + GameRunId() + "\"" +
            R"(,"resourceVersion":)" + st.resourceVersion.Json() +
            (coverIndex ? R"(,"coverIndex":)" + *coverIndex : std::string{}) +
            R"(,"coverUpdates":)" + st.coverUpdates.Json(st.resourceVersion) +
            R"(,"swingRuntime":)" + st.roarPerformance.SwingStatus() +
            R"(,"antialiasing":)" + st.antialiasing.Status() +
            R"(,"taaSettings":)" + (st.show.output.Visible() ? st.show.output.TaaStatus() : st.roarPerformance.TaaStatus()) +
            R"(,"nativeOcclusionTest":)" + (st.nativeOcclusionTest ? "true" : "false") +
            R"(,"nativeOcclusionTestApplied":)" + (st.nativeOcclusionTestApplied && st.roarPerformance.StageCameraOutput() ? "true" : "false") +
            R"(,"nativeOcclusionActorOverrides":)" + std::to_string(st.roarPerformance.ActorOcclusionOverrideCount()) +
            R"(,"nativeOcclusionRestoreFailures":)" + std::to_string(st.roarPerformance.ActorOcclusionRestoreFailures()) +
            R"(,"nativePresetCameraActive":)" + (st.roarPerformance.NativeCameraActive() ? "true" : "false") +
            R"(,"liveFrameRate":)" + st.liveFrameRate.Json(GetTickCount64()) +
            R"(,"liveFrameRateRendered":)" + (st.measureStageRender ? "true" : "false") +
            R"(,"depthPerformance":)" + st.roarPerformance.DepthPerformance() +
            R"(,"cameraFrameRate":)" +
                (st.roarPerformance.CameraActive() && st.performanceCamera && st.measureCameraSamples
                    ? st.cameraFrameRate.Json(GetTickCount64()) : "null") +
            R"(,"presetCameraRenderWrites":)" + std::to_string(st.roarPerformance.CameraRenderWrites()) +
            R"(,"exclusiveStart":)" + std::to_string(st.roarPerformance.ExclusiveFrom()) +
            R"(,"exclusiveEnd":)" + std::to_string(st.roarPerformance.ExclusiveUntil()) +
            R"(,"exclusiveUnit":)" + std::to_string(st.roarPerformance.ExclusiveUnit()) +
            R"(,"endingCameraCount":)" + std::to_string(st.roarPerformance.EndingCameraCount()) +
            R"(,"endingCameraIndex":)" + std::to_string(st.roarPerformance.EndingCameraIndex()) +
            R"(,"panoramaMask":)" + std::to_string(st.roarPerformance.PanoramaMask()) +
            R"(,"panoramaChoice":)" + std::to_string(st.roarPerformance.PanoramaChoice()) +
            R"(,"panoramaActive":)" + std::to_string(st.roarPerformance.PanoramaActive()) +
            R"(,"panoramaForced":)" + (st.roarPerformance.PanoramaForced()?"true":"false") +
            R"(,"presetCameraShot":)" + std::to_string(st.roarPerformance.CameraShot()) +
            R"(,"presetFocusConfirmed":)" + (st.roarPerformance.FocusConfirmed() ? "true" : "false") +
            R"(,"presetVolumeFocusConfirmed":)" + (st.roarPerformance.VolumeFocusConfirmed() ? "true" : "false") +
            R"(,"monitorSourceFocal":)" + std::to_string(st.roarPerformance.MonitorFocal()) +
            R"(,"monitorSourceFov":)" + std::to_string(st.roarPerformance.MonitorFov()) +
            R"(,"waterEffects":)" + st.roarPerformance.WaterEffectStatus() +
            R"(,"cameraOverlayCount":)" + std::to_string(st.roarPerformance.CameraOverlayCount()) +
            R"(,"cameraOverlayActive":)" + std::to_string(st.roarPerformance.CameraOverlayActive()) +
            R"(,"cameraOverlayPlacements":)" + std::to_string(st.roarPerformance.CameraOverlayPlacements()) +
            R"(,"cameraOverlaySyncs":)" + std::to_string(st.roarPerformance.CameraOverlaySyncs()) +
            R"(,"monitorBindings":)" + st.roarPerformance.MonitorBindingStatus() +
            R"(,"monitorSourceCount":)" + std::to_string(st.roarPerformance.MonitorSourceCount()) +
            R"(,"monitorPipelineRestored":)" + std::to_string(st.roarPerformance.MonitorPipelineRestored()) +
            R"(,"monitorTextureReady":)" + (st.roarPerformance.MonitorTextureReady() ? "true" : "false") +
            R"(,"monitorVideoCount":)" + std::to_string(st.roarTimeline.MonitorVideoCount()) +
            R"(,"monitorNativePlaying":)" + (st.roarTimeline.MonitorPlaying() ? "true" : "false") +
            R"(,"monitorVideoFrame":)" + std::to_string(st.monitorStatusFrame) +
            R"(,"actorAODraws":)" + std::to_string(st.actorAODraws.load()) +
            R"(,"hiddenUnboundAOSkips":)" + std::to_string(st.hiddenAOSkips.load()) +
            R"(,"hiddenUnboundShadowGroups":)" + std::to_string(st.roarPerformance.HiddenActorShadowGroups()) +
            R"(,"hiddenUnboundCasterLeaks":)" + std::to_string(st.roarPerformance.HiddenCasterLeaks()) +
            R"(,"pausedPhotoAudioSources":)" + std::to_string(st.photographyAudio.Count()) +
            R"(,"sleepingUnboundActors":)" + std::to_string(st.roarPerformance.SleepingActorCount()) +
            R"(,"hiddenUnboundActorRenderers":)" + std::to_string(st.roarPerformance.HiddenActorRendererCount()) +
            R"(,"stageActorRenderers":)" + std::to_string(st.roarPerformance.CasterRenderers()) +
            R"(,"stageActorCasters":)" + std::to_string(st.roarPerformance.CasterEnabledCount()) +
            R"(,"stageActorRendererLayers":)" + std::to_string(st.roarPerformance.CasterLayers()) +
            R"(,"directionalLightStatus":)" + ExternalPackages::JsonString(st.roarPerformance.Directional().State()) +
            R"(,"actorLightAnchorsReady":)" + std::to_string(st.roarPerformance.ActorLightAnchorsReady()) +
            R"(,"actorLightAnchorsFollowing":)" + std::to_string(st.roarPerformance.ActorLightAnchorsFollowing()) +
            R"(,"headLightSourcesBound":)" + std::to_string(st.roarPerformance.HeadLightSourcesBound()) +
            R"(,"virtualCast":)" + st.roarPerformance.VirtualCastStatus() +
            R"(,"nativeHeadMask":)" + std::to_string(st.roarPerformance.NativeHeadMask()) +
            R"(,"headCorrections":)" + std::to_string(st.roarPerformance.HeadCorrections()) +
            R"(,"directNativeSkips":)" + std::to_string(st.roarPerformance.DirectNativeSkips()) +
            R"(,"directManualWrites":)" + std::to_string(st.roarPerformance.DirectManualWrites()) +
            R"(,"actorLightLookAtReady":)" + std::to_string(st.roarPerformance.ActorLightLookAtReady()) +
            R"(,"actorLightLookAtFollowing":)" + std::to_string(st.roarPerformance.ActorLightLookAtFollowing()) +
            R"(,"actorLightLookAtFailures":)" + std::to_string(st.roarPerformance.ActorLightLookAtFailures()) +
            R"(,"actorLightRefreshFailed":)" + (st.roarTimeline.ActorLightRefreshFailed() ? "true" : "false") +
            R"(,"directionalLightActive":)" + (st.roarPerformance.DirectionalEnabled() ? "true" : "false") +
            R"(,"directionalLightLateCorrections":)" + std::to_string(st.roarPerformance.Directional().LateCorrections()) +
            R"(,"directionalLightMaxLateAngle":)" + std::to_string(st.roarPerformance.Directional().LateAngle()) +
            R"(,"directionalLightExpected":)" + std::to_string(st.roarPerformance.Directional().Expected()) +
            R"(,"directionalLightIntensity":)" + std::to_string(st.roarPerformance.Directional().Actual()) +
            R"(,"directionalLightShadowStrength":)" + std::to_string(st.roarPerformance.Directional().Shadow()) +
            R"(,"availableLightingGroups":)" + std::to_string(st.stageEquipment.Available()) +
            R"(,"enabledLightingGroups":)" + std::to_string(st.lightingGroups & st.stageEquipment.Available()) +
            R"(,"nativeLightingClock":)" + (st.roarTimeline.NativeLightingClock() ? "true" : "false") +
            R"(,"nativeLightingClockCorrections":)" + std::to_string(st.roarTimeline.MasterCorrections()) +
            R"(,"lightDirectorTime":)" + std::to_string(st.roarTimeline.LightingTimes()[0]) +
            R"(,"equipmentDirectorTime":)" + std::to_string(st.roarTimeline.LightingTimes()[1]) +
            R"(,"goboDirectorTime":)" + std::to_string(st.roarTimeline.LightingTimes()[2]) +
            R"(,"equipmentReceiverBound":)" + (st.stageEquipment.ReceiverBound() ? "true" : "false") +
            R"(,"equipmentBindingCount":)" + std::to_string(st.stageEquipment.BindingCount()) +
            R"(,"campusCartLightBound":)" + (st.stageEquipment.CampusCartLightBound() ? "true" : "false") +
            R"(,"gobo02TrackAvailable":)" + (st.roarTimeline.Gobo02TrackAvailable() ? "true" : "false") +
            R"(,"gobo02TrackEnabled":)" + (st.pendingGobo02Track.value_or(st.roarTimeline.Gobo02TrackEnabled()) ? "true" : "false") +
            R"(,"goboActorRangeGuardReady":)" + (st.stageEquipment.GoboRangeBound() ? "true" : "false") +
            R"(,"goboActorRangeGuardSuppressed":)" + (st.stageEquipment.GoboRangeSuppressed() ? "true" : "false") +
            R"(,"goboNearestActorBoundsDistance":)" + (std::isfinite(st.stageEquipment.GoboActorDistance()) ?
                std::to_string(st.stageEquipment.GoboActorDistance()) : "null") +
            R"(,"stageFogOverrides":)" + std::to_string(st.stageEquipment.FogOverrides()) +
            R"(,"stageFogSuppressedOverrides":)" + std::to_string(st.stageEquipment.SuppressedFogOverrides()) +
            R"(,"activeLaserLengths":)" + std::to_string(st.stageEquipment.LiveLasers()) +
            R"(,"lightShaftActive":)" + (st.roarPerformance.LightShaftEnabled() ? "true" : "false") +
            R"(,"lightShaftIntensity":)" + std::to_string(st.roarPerformance.LightShaftIntensity()) +
            R"(,"backgroundCameraBound":)" + (st.roarPerformance.BackgroundCameraBound() ? "true" : "false") +
            R"(,"titanOverlayActive":)" + (st.roarPerformance.TitanOverlayActive() ? "true" : "false") +
            R"(,"stageSubtitleStatus":)" + ExternalPackages::JsonString(st.roarPerformance.StageSubtitleStatus()) +
            R"(,"stageSubtitleActive":)" + (st.roarPerformance.StageSubtitleActive() ? "true" : "false") +
            R"(,"subtitlesReady":)" + (subtitlesReady ? "true" : "false") +
            R"(,"subtitlesEnabled":)" + (st.subtitlesEnabled ? "true" : "false") +
            R"(,"subtitleOverlayEnabled":)" + (st.subtitleOverlayEnabled ? "true" : "false") +
            R"(,"currentSubtitle":)" + ExternalPackages::JsonString(currentSubtitle) +
            R"(,"currentSubtitleZh":)" + ExternalPackages::JsonString(SubtitleTranslation(st, currentSubtitle)) +
            R"(,"backgroundPlaneDistance":)" + std::to_string(st.roarPerformance.BackgroundPlaneDistance()) +
            R"(,"nativeSceneSkyStatus":)" + ExternalPackages::JsonString(st.stageSky.SkyStatus()) +
            R"(,"nativeSceneSkySource":)" + ExternalPackages::JsonString(st.stageSky.SkySource()) +
            R"(,"nativeSceneSkyActive":)" + (st.stageSky.NativeSkyActive() ? "true" : "false") +
            R"(,"nativeLightProbeStatus":")" + (st.runner.venue.environment ?
                st.runner.venue.probes.Status() : st.stageProbes.Status()) + "\"" +
            R"(,"nativeEnvironmentRenders":)" + std::to_string(st.stageProbes.VenueRenders()) +
            R"(,"activeLightProbeCount":)" + std::to_string(st.runner.venue.environment ?
                st.runner.venue.probes.count : st.stageProbes.Count()) +
            R"(,"blackSceneSkyActive":)" + (st.stageSky.Active() ? "true" : "false") +
            R"(,"backgroundViewport":)" + backgroundViewport +
            R"(,"backgroundMovieStatus":)" + ExternalPackages::JsonString(movies.Status()) +
            R"(,"backgroundLateSamples":)" + std::to_string(movies.LateSamples()) +
            R"(,"backgroundExpiredSamples":)" + std::to_string(movies.ExpiredSamples()) +
            R"(,"backgroundExpectedFrame":)" + std::to_string(movies.ExpectedFrame()) +
            R"(,"backgroundActivePlayer":)" + std::to_string(movies.Selected()) +
            R"(,"backgroundMovies":)" + backgroundMovies +
            R"(,"backgroundPreparedMovies":)" + std::to_string(movies.PreparedCount()) +
            R"(,"backgroundPreparation":)" + ExternalPackages::JsonString(movies.PreparationStatus()) +
            R"(,"backgroundStatus":)" + ExternalPackages::JsonString(st.roarPerformance.BackgroundStatus()) +
            R"(,"virtualActorEffectAvailable":)" + (st.roarPerformance.VirtualActorEffectAvailable() ? "true" : "false") +
            R"(,"virtualActorEffectEnabled":)" + (st.roarPerformance.VirtualActorEffectEnabled() ? "true" : "false") +
            R"(,"virtualActorEffectStatus":)" + ExternalPackages::JsonString(st.roarPerformance.VirtualActorEffectStatus()) +
            R"(,"offscreenMonitorTrackAvailable":)" + ((st.roarTimeline.AvailableTracks() & (1u << 6)) ? "true" : "false") +
            R"(,"presetFocusTargetCount":)" + std::to_string(st.roarPerformance.FocusTargetCount()) +
            R"(,"presetFocusDistance":)" + std::to_string(st.roarPerformance.SampledFocusDistance()) +
            R"(,"presetSignedFocusDepth":)" + (std::isfinite(st.roarPerformance.SignedFocusDepth()) ?
                std::to_string(st.roarPerformance.SignedFocusDepth()) : "null") +
            R"(,"presetFocusBinding":)" + ExternalPackages::JsonString(st.roarPerformance.FocusBinding()) +
            R"(,"presetFocusActorSlot":)" + std::to_string(st.roarPerformance.FocusActorSlot()) +
            R"(,"presetControllerFocusVolumes":)" + std::to_string(st.roarPerformance.ControllerFocusVolumeCount()) +
            R"(,"presetRenderDepthStatus":)" + ExternalPackages::JsonString(st.roarPerformance.RenderDepthStatus()) +
            R"(,"presetDepthVolumeMask":)" + std::to_string(st.roarPerformance.SampledDepthVolumeMask()) +
            R"(,"presetFocusStatus":)" + ExternalPackages::JsonString(st.roarPerformance.FocusStatus()) +
            R"(,"photographyCameraShadowsEnabled":)" + (st.roarPerformance.StageShadowsConfirmed() ? "true" : "false") +
            R"(,"actorShadowRendererFeature":)" + std::to_string(st.roarPerformance.ActorShadowRendererFeature()) +
            R"(,"actorShadowPassSupports":)" + std::to_string(st.roarPerformance.ActorShadowPassSupports()) +
            R"(,"actorShadowMapAllocated":)" + std::to_string(st.roarPerformance.ActorShadowMapAllocated()) +
            R"(,"actorShadowFilterMask":)" + std::to_string(st.roarPerformance.ActorShadowFilterMask()) +
            R"(,"actorShadowPassStrength":)" + std::to_string(st.roarPerformance.ActorShadowPassStrength()) +
            R"(,"nativeScreenSourceCount":)" + std::to_string(st.performanceProfile.Find("nativeScreenSources") ?
                st.performanceProfile.Find("nativeScreenSources")->Size() : 0) +
            R"(,"photographyVolumeMask":)" + std::to_string(st.roarPerformance.PhotographyVolumeMask()) +
            R"(,"originalBackgroundCollidersReady":)" + (st.originalBackgroundCollidersReady ? "true" : "false") +
            R"(,"externalForceIsolation":)" + st.show.forces.Status() +
            R"(,"automaticColliderIsolation":)" + ((st.show.forces.Active() || st.liveBackground.Active()) && st.originalBackgroundCollidersReady ? "true" : "false") +
            R"(,"backgroundColliderCount":)" + std::to_string(st.originalBackgroundColliders.ComponentCount()) +
            R"(,"suppressOriginalColliders":)" + (st.suppressOriginalColliders ? "true" : "false") +
            R"(,"presetActorsActive":)" + (st.roarPerformance.ActorsActive() ? "true" : "false") +
            R"(,"presetCast":[)" + std::to_string(st.performanceCast[0]) + "," + std::to_string(st.performanceCast[1]) + "," + std::to_string(st.performanceCast[2]) +
            R"(],"performancePlacements":)" + placements + R"(,"performers":)" + performers + R"(,"performanceError":)" +
            ExternalPackages::JsonString(st.performanceError ? st.performanceError : "") + "}}";
    }
    const uint32_t needed = static_cast<uint32_t>(reply.size() + 1);
    if (requiredBytes) *requiredBytes = needed;
    if (!responseJson || responseCapacity < needed) return GAKU_E_SIZE;
    std::memcpy(responseJson, reply.c_str(), needed);
    return GAKU_OK;
}

static void WebPanel_OnShutdown(void*) { State().packages.CloseDialog(); }

static GakuWebPanelServiceV1 g_webPanelService{
    GAKU_WEB_PANEL_VERSION,
    sizeof(GakuWebPanelServiceV1),
    nullptr,
    &WebPanel_GetAssets,
    &WebPanel_OnShow,
    &WebPanel_OnHide,
    &WebPanel_OnUiTick,
    &WebPanel_SetEventSink,
    &WebPanel_HandleMessage,
    &WebPanel_OnShutdown,
};

static HMODULE g_selfModule = nullptr;

// Only query Unity handles from the same thread that built the visibility mask.
static bool FilterHiddenActorAO(void* actor) {
    auto& st=State();
    if (!actor || st.hiddenAOThread.load()!=GetCurrentThreadId()) return false;
    ++st.actorAODraws;
    if (!st.roarPerformance.HiddenActorAO(st.il2cpp,actor)) return false;
    if (++st.hiddenAOSkips==1 && st.logService.write)
        st.logService.write(st.logService.context,GAKU_LOG_INFO,"[GakuStage] skipped hidden photography actor AO draw");
    return true;
}
struct ActorAOFilter { uint32_t version, size; bool (*hidden)(void*); };

// Motion already owns this draw callback when present. Standalone Stage uses
// the Loader's exclusive hook only when there is no Motion provider.
struct StandaloneActorAO {
    using Draw = void(*)(void*,void*,void*,void*,void*);
    static inline Draw original{};
    GakuHookService hooks{};
    void* target{};
    bool checked{};
    static void Render(void* pass,void* cmd,void* actor,void* planes,void* method) {
        if (!FilterHiddenActorAO(actor) && original) original(pass,cmd,actor,planes,method);
    }
    void Ensure(StageRuntimeState& st) {
        if (checked) return;
        checked=true;
        auto& host=st.host;
        GakuWebPanelServiceV1 motion{};
        if (!host.queryService || GetModuleHandleW(L"GakuMotion.dll") ||
            host.queryService(host.hostContext,"gakumotion.web-panel/v1",1,sizeof(motion),&motion)==GAKU_OK) return;
        auto& il=st.il2cpp;
        auto* cls=il.FindClass("VL.Rendering","DownscalePass");
        auto* method=il.FindMethodWithParams(cls,"RenderActorAO",3,"CommandBuffer","IVLActorController");
        if (!method) return;
        auto* arg=il.typeGetName(il.methodGetParam(method,2));
        const bool match=arg && std::string_view(arg)=="VL.Rendering.CameraPlanes&";
        auto release=reinterpret_cast<void(*)(void*)>(GetProcAddress(GetModuleHandleW(L"GameAssembly.dll"),"il2cpp_free"));
        if (arg && release) release(arg);
        auto* address=*static_cast<void**>(method);
        if (match && address && host.queryService(host.hostContext,GAKU_SERVICE_HOOKS,1,sizeof(hooks),&hooks)==GAKU_OK &&
            hooks.acquire && hooks.release && hooks.acquire(hooks.context,address,reinterpret_cast<void*>(&Render),
                reinterpret_cast<void**>(&original))==GAKU_OK) target=address;
    }
    void Close() {
        State().hiddenAOThread.store(0);
        if (target) hooks.release(hooks.context,target);
        target=nullptr;
        checked=false;
    }
};
static StandaloneActorAO standaloneActorAO;

static bool OwnsPhotographyBackground() {
    return State().ownsPhotographyBackground.load();
}

static GakuStatus InvokeStageTestTool(void* method, const char* args, uint32_t capacity,
        char* response, uint32_t* needed) {
    const auto request = std::string(R"({"v":1,"id":1,"type":"request","method":")") +
        static_cast<const char*>(method) + "\",\"params\":" + (args ? args : "{}") + "}";
    return WebPanel_HandleMessage(nullptr, request.c_str(), capacity, response, needed);
}

template <bool Mount>
static GakuStatus InvokeExternalPackageTool(void*, const char* args, uint32_t capacity,
        char* response, uint32_t* requiredBytes) {
    Value params;
    std::string error;
    const char* failure = "请提供包列表中的文件名。";
    std::string reply;
    if (args && GakuMotion::jsonlite::ParseText(args, params, error) && params.IsObject() && params.Size() == 1) {
        const auto* file = params.Find("fileName");
        if (file && file->IsString() && file->stringValue.size() <= 4 * 255) {
            const auto& name = file->stringValue;
            reply = std::string("{\"ok\":true,\"result\":{\"") + (Mount ? "fileName" : "selection") +
                "\":" + ExternalPackages::JsonString(name) + "}}";
            // GakuAutoTools retries size queries; do not dispatch a mount on the sizing call.
            const auto size = static_cast<uint32_t>(reply.size() + 1);
            if (!response || capacity < size) {
                if (requiredBytes) *requiredBytes = size;
                return GAKU_E_SIZE;
            }
            if constexpr (Mount) failure = MountCatalogBundle(name);
            else failure = State().packages.Select(name) ? nullptr : "舞台包不存在或格式不受支持。";
        }
    }
    if (failure) reply = std::string("{\"ok\":false,\"error\":{\"code\":\"unavailable\",\"message\":") +
        ExternalPackages::JsonString(failure) + "}}";
    const auto size = static_cast<uint32_t>(reply.size() + 1);
    if (requiredBytes) *requiredBytes = size;
    if (!response || capacity < size) return GAKU_E_SIZE;
    std::memcpy(response, reply.c_str(), size);
    return GAKU_OK;
}

static GakuStatus InvokeNativeCriProbe(void*, const char*, uint32_t capacity,
        char* response, uint32_t* requiredBytes) {
    auto& state = State();
    std::lock_guard lock(state.mutex);
    const auto reply = std::string(R"({"ok":true,"result":)") + InspectNativeCri(state.il2cpp) + "}";
    const auto needed = static_cast<uint32_t>(reply.size() + 1);
    if (requiredBytes) *requiredBytes = needed;
    if (!response || capacity < needed) return GAKU_E_SIZE;
    std::memcpy(response, reply.c_str(), needed);
    return GAKU_OK;
}

static GakuStatus InvokeNativeMonitorProbe(void*, const char*, uint32_t capacity,
        char* response, uint32_t* requiredBytes) {
    auto& st = State();
    std::lock_guard lock(st.mutex);
    const auto reply = std::string(R"({"ok":true,"result":)") + InspectNativeMonitor(st.il2cpp) + "}";
    const auto needed = static_cast<uint32_t>(reply.size() + 1);
    if (requiredBytes) *requiredBytes = needed;
    if (!response || capacity < needed) return GAKU_E_SIZE;
    std::memcpy(response, reply.c_str(), needed);
    return GAKU_OK;
}

#include "StageLiveCastProbe.inl"

static GakuStatus InvokeStageActorProbe(void*, const char* request, uint32_t capacity,
        char* response, uint32_t* requiredBytes) {
    auto& st = State();
    std::lock_guard lock(st.mutex);
    GakuMotion::jsonlite::Value params;
    std::string error;
    if (!GakuMotion::jsonlite::ParseText(request ? request : "{}", params, error) || !params.IsObject())
        return GAKU_E_INVALID_ARGUMENT;
    const int actor = params.IntPath("actor", 0);
    const StageSkeletonProbe skeleton{
        static_cast<size_t>(std::max(0, params.IntPath("offset", 0))),
        static_cast<size_t>(actor ? std::clamp(params.IntPath("limit", 64), 0, 128) : 0)};
    auto* time = st.il2cpp.ready ? st.il2cpp.FindClass("UnityEngine", "Time") : nullptr;
    auto* getFrame = time ? st.il2cpp.classGetMethod(time, "get_frameCount", 0) : nullptr;
    const auto reply = std::string(R"({"ok":true,"result":{"time":)") + std::to_string(st.timeSeconds) +
        R"(,"unityFrame":)" + (getFrame ? std::to_string(st.il2cpp.ReadValue<int>(getFrame, nullptr)) : "null") +
        (params.BoolPath("liveSample",false) ? std::string(R"(,"liveSample":)") + SampleLiveCast(st.il2cpp) : std::string{}) +
        R"(,"actors":)" + st.roarPerformance.InspectActorParameters(st.il2cpp, actor, skeleton) +
        R"(,"initialResetComparison":)" + st.roarPerformance.InitialResetComparisonReport() +
        R"(,"firstEvaluation":)" + st.roarPerformance.FirstEvaluationReport() +
        R"(,"photographyGraphsRestored":)" + std::to_string(st.roarPerformance.PhotographyGraphsRestored()) +
        R"(,"photographyGraphsUnavailable":)" + std::to_string(st.roarPerformance.PhotographyGraphsUnavailable()) +
        R"(,"photographyControllersRestored":)" + std::to_string(st.roarPerformance.PhotographyControllersRestored()) +
        R"(,"photographyControllersUnavailable":)" + std::to_string(st.roarPerformance.PhotographyControllersUnavailable()) +
        R"(,"photographyPosesRestored":)" + std::to_string(st.roarPerformance.PhotographyPosesRestored()) +
        R"(,"swingClock":)" + st.roarPerformance.SwingTimeReport() +
        R"(,"swingOrigin":)" + ExternalPackages::JsonString(st.roarPerformance.SwingOriginStatus()) +
        R"(,"photographyPosesUnavailable":)" + std::to_string(st.roarPerformance.PhotographyPosesUnavailable()) + "}}";
    const auto needed = static_cast<uint32_t>(reply.size() + 1);
    if (requiredBytes) *requiredBytes = needed;
    if (!response || capacity < needed) return GAKU_E_SIZE;
    std::memcpy(response, reply.c_str(), needed);
    return GAKU_OK;
}

enum class SwingProbeOperation { Start, Read, Stop };

static GakuStatus InvokeStageLightingProbe(void*, const char* args, uint32_t capacity,
        char* response, uint32_t* requiredBytes) {
    GakuMotion::jsonlite::Value params;
    std::string error, reply;
    const bool valid = GakuMotion::jsonlite::ParseText(args ? args : "{}", params, error) && params.IsObject();
    const auto action = valid ? params.StringPath("action", "") : "";
    if ((action == "start" || action == "stop") && (!response || capacity < 512)) {
        if (requiredBytes) *requiredBytes = 512;
        return GAKU_E_SIZE;
    }
    auto& st = State();
    std::lock_guard lock(st.mutex);
    auto& performance = st.roarPerformance;
    const bool nativeCamera = valid && params.BoolPath("nativeCamera", false);
    if (action == "start" && nativeCamera && st.sourceKind != GAKU_STAGE_SOURCE_NONE) {
        reply = R"({"ok":false,"error":"stage_mounted_for_native_camera_probe"})";
    } else if (action == "start" && !nativeCamera && !performance.CameraActive()) {
        reply = R"({"ok":false,"error":"preset_camera_not_active"})";
    } else if (action == "read" || action == "start" || action == "stop") {
        bool success = true;
        if (action == "start") {
            std::vector<int> otherIds;
            if (const auto* ids = params.Find("otherFixtureIds"); ids && ids->IsArray() && ids->Size() <= 512)
                for (const auto& id : ids->arrayItems) if (const int value = id.AsInt(0)) otherIds.push_back(value);
            std::sort(otherIds.begin(), otherIds.end());
            otherIds.erase(std::unique(otherIds.begin(), otherIds.end()), otherIds.end());
            const auto mode = params.StringPath("fixtureMode", "");
            const int scene = nativeCamera && mode == "customOff" ? params.IntPath("scene", 0) :
                (nativeCamera ? 0 : st.roarRunner.mountedSceneHandle);
            success = performance.StartLightingProbe(st.il2cpp, st.host, std::clamp(params.IntPath("frames", 180), 1, 360), nativeCamera,
                params.BoolPath("watchSpotlights", false), scene, mode, params.IntPath("fixture", -1), otherIds);
        }
        if (action == "stop") performance.StopLightingProbe();
        const auto offset = std::clamp(params.IntPath("offset", 0), 0, 360);
        const auto limit = action == "read" ? std::clamp(params.IntPath("limit", 8), 0, 16) : 0;
        reply = std::string(success ? R"({"ok":true,"result":)" : R"({"ok":false,"result":)") +
            performance.LightingProbeReport(offset, limit) + "}";
    } else {
        reply = R"({"ok":false,"error":"invalid_parameters"})";
    }
    const auto needed = static_cast<uint32_t>(reply.size() + 1);
    if (requiredBytes) *requiredBytes = needed;
    if (!response || capacity < needed) return GAKU_E_SIZE;
    std::memcpy(response, reply.c_str(), needed);
    return GAKU_OK;
}

static GakuStatus InvokeStageFaceProbe(void*, const char* args, uint32_t capacity,
        char* response, uint32_t* requiredBytes) {
    constexpr uint32_t maxReply = 512;
    if (!response || capacity < maxReply) {
        if (requiredBytes) *requiredBytes = maxReply;
        return GAKU_E_SIZE;
    }
    auto& st = State();
    std::lock_guard lock(st.mutex);
    GakuMotion::jsonlite::Value params;
    std::string error, reply;
    if (!GakuMotion::jsonlite::ParseText(args ? args : "{}", params, error) || !params.IsObject()) {
        reply = R"({"ok":false,"error":"invalid_parameters"})";
    } else if (const int actor = params.IntPath("actor", 0); actor &&
        !st.roarPerformance.ArmFaceProbe(actor, std::clamp(params.IntPath("frames", 90), 1, 180))) {
        reply = R"({"ok":false,"error":"no_bound_actor_or_face_probe_unavailable"})";
    } else {
        reply = std::string(R"({"ok":true,"result":)") + st.roarPerformance.FaceProbeReport() + "}";
    }
    const auto needed = static_cast<uint32_t>(reply.size() + 1);
    if (requiredBytes) *requiredBytes = needed;
    if (capacity < needed) return GAKU_E_SIZE;
    std::memcpy(response, reply.c_str(), needed);
    return GAKU_OK;
}

template<SwingProbeOperation operation>
static GakuStatus InvokeStageSwingProbe(void*, const char* args, uint32_t capacity,
        char* response, uint32_t* requiredBytes) {
    if constexpr (operation != SwingProbeOperation::Read) {
        if (!response || capacity < 512) {
            if (requiredBytes) *requiredBytes = 512;
            return GAKU_E_SIZE;
        }
    }
    auto& st = State();
    std::lock_guard lock(st.mutex);
    GakuMotion::jsonlite::Value params;
    std::string error, reply;
    if (!GakuMotion::jsonlite::ParseText(args ? args : "{}", params, error) || !params.IsObject()) {
        reply = R"({"ok":false,"error":"invalid_parameters"})";
    } else if (params.BoolPath("neutralSceneForces",false)) {
        reply=R"({"ok":false,"error":"probe_is_read_only"})";
    } else if constexpr (operation == SwingProbeOperation::Start) {
        const bool armed = st.roarPerformance.ArmSwingProbe(params.IntPath("actor", 0),
            params.FloatPath("from", -1), params.FloatPath("to", -1), params.IntPath("maxFrames", 240));
        reply = armed ? R"({"ok":true,"result":{"status":"armed"}})"
                      : R"({"ok":false,"error":"actor_not_bound_invalid_window_or_probe_active"})";
    } else if constexpr (operation == SwingProbeOperation::Stop) {
        st.roarPerformance.StopSwingProbe(st.il2cpp);
        reply = R"({"ok":true})";
    } else {
        const auto offset = static_cast<size_t>(std::max(0, params.IntPath("offset", 0)));
        const auto limit = static_cast<size_t>(std::clamp(params.IntPath("limit", 0), 0, 16));
        reply = std::string(R"({"ok":true,"result":)") + st.roarPerformance.SwingProbeReport(offset, limit) + '}';
    }
    const auto needed = static_cast<uint32_t>(reply.size() + 1);
    if (requiredBytes) *requiredBytes = needed;
    if (!response || capacity < needed) return GAKU_E_SIZE;
    std::memcpy(response, reply.c_str(), needed);
    return GAKU_OK;
}

static GakuStatus InvokeLiveSceneProbe(void*, const char*, uint32_t capacity,
        char* response, uint32_t* requiredBytes) {
    auto& st = State();
    std::lock_guard lock(st.mutex);
    auto& il = st.il2cpp;
    std::string reply = R"({"ok":false,"error":"il2cpp_unavailable"})";
    if (il.Resolve()) {
        auto num = [](double v) { return std::isfinite(v) ? std::to_string(v) : "null"; };
        auto wideJson = [](const std::wstring& w) {
            const auto u8 = std::filesystem::path(w).u8string();
            return ExternalPackages::JsonString(std::string_view(reinterpret_cast<const char*>(u8.data()), u8.size()));
        };
        auto* camClass = il.FindClass("UnityEngine", "Camera");
        auto* lightClass = il.FindClass("UnityEngine", "Light");
        auto* getMain = camClass ? il.classGetMethod(camClass, "get_main", 0) : nullptr;
        auto* mainCam = getMain ? il.Invoke(getMain, nullptr) : nullptr;
        std::string camJson = "null";
        if (mainCam && camClass) {
            auto* getFov = il.classGetMethod(camClass, "get_fieldOfView", 0);
            auto* getAspect = il.classGetMethod(camClass, "get_aspect", 0);
            auto* getFocal = il.classGetMethod(camClass, "get_focalLength", 0);
            auto* getPhys = il.classGetMethod(camClass, "get_usePhysicalProperties", 0);
            auto* getW = il.classGetMethod(camClass, "get_pixelWidth", 0);
            auto* getH = il.classGetMethod(camClass, "get_pixelHeight", 0);
            auto* getRect = il.classGetMethod(camClass, "get_rect", 0);
            auto* getProj = il.classGetMethod(camClass, "get_projectionMatrix", 0);
            auto* getMask = il.classGetMethod(camClass, "get_cullingMask", 0);
            const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, mainCam));
            const float fov = getFov ? il.ReadValue<float>(getFov, mainCam, NAN) : NAN;
            const float aspect = getAspect ? il.ReadValue<float>(getAspect, mainCam, NAN) : NAN;
            const float focal = getFocal ? il.ReadValue<float>(getFocal, mainCam, NAN) : NAN;
            const bool phys = getPhys && il.ReadBool(getPhys, mainCam);
            const int pw = getW ? il.ReadValue<int>(getW, mainCam, 0) : 0;
            const int ph = getH ? il.ReadValue<int>(getH, mainCam, 0) : 0;
            const int mask = getMask ? il.ReadValue<int>(getMask, mainCam, 0) : 0;
            const auto rect = getRect ? il.ReadValue<std::array<float, 4>>(getRect, mainCam, {NAN,NAN,NAN,NAN}) : std::array<float, 4>{NAN,NAN,NAN,NAN};
            const auto proj = getProj ? il.ReadValue<std::array<float, 16>>(getProj, mainCam, {}) : std::array<float, 16>{};
            auto* component = il.FindClass("UnityEngine", "Component");
            auto* urpClass = il.FindClass("UnityEngine.Rendering.Universal", "UniversalAdditionalCameraData");
            auto* getComponent = il.FindMethodWithParams(component, "GetComponent", 1, "System.Type");
            void* cameraType[]{urpClass ? il.typeGetObject(il.classGetType(urpClass)) : nullptr};
            auto* data = cameraType[0] ? il.Invoke(getComponent, mainCam, cameraType) : nullptr;
            std::string urp = "null";
            if (data) {
                auto* shadows = il.classGetMethod(urpClass, "get_renderShadows", 0);
                auto* post = il.classGetMethod(urpClass, "get_renderPostProcessing", 0);
                auto* layers = il.classGetMethod(urpClass, "get_volumeLayerMask", 0);
                const auto readFlag = [&](void* getter) -> const char* {
                    return getter ? (il.ReadBool(getter, data) ? "true" : "false") : "null";
                };
                urp = std::string(R"({"renderShadows":)") + readFlag(shadows) +
                    R"(,"renderPostProcessing":)" + readFlag(post) +
                    R"(,"volumeLayerMask":)" + (layers ? std::to_string(il.ReadValue<uint32_t>(layers, data)) : "null") + "}";
            }
            camJson = std::string(R"({"name":)") + wideJson(name) +
                R"(,"fov":)" + num(fov) + R"(,"aspect":)" + num(aspect) + R"(,"focalLength":)" + num(focal) +
                R"(,"physical":)" + (phys ? "true" : "false") + R"(,"pixelWidth":)" + std::to_string(pw) +
                R"(,"pixelHeight":)" + std::to_string(ph) + R"(,"cullingMask":)" + std::to_string(mask) +
                R"(,"rect":[)" + num(rect[0]) + "," + num(rect[1]) + "," +
                num(rect[2]) + "," + num(rect[3]) + R"(],"proj0":)" + num(proj[0]) + R"(,"proj5":)" + num(proj[5]) + R"(,"urp":)" + urp + "}";
        }
        std::string cameras = "[";
        auto* getAllCameras = camClass ? il.classGetMethod(camClass, "get_allCameras", 0) : nullptr;
        if (auto* list = getAllCameras ? il.Invoke(getAllCameras, nullptr) : nullptr) {
            auto* pin = il.gcNew(list, true);
            auto* getId = il.classGetMethod(il.FindClass("UnityEngine", "Object"), "GetInstanceID", 0);
            auto* getTarget = il.classGetMethod(camClass, "get_targetTexture", 0);
            auto* getDepth = il.classGetMethod(camClass, "get_depth", 0);
            auto* getMask = il.classGetMethod(camClass, "get_cullingMask", 0);
            auto** items = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
            auto count = il.arrayLength(list);
            bool first = true;
            for (uintptr_t i = 0; i < count; ++i) {
                auto* cam = items[i];
                if (!cam) continue;
                if (!first) cameras += ",";
                first = false;
                auto* go = il.Invoke(il.mComponentGetGo, cam);
                auto scene = go ? il.ReadSceneHandle(go) : 0;
                void* sceneArgs[]{&scene};
                const auto sceneName = scene ? LiveBundleMountRunner::ReadString(il.Invoke(il.mSceneGetName, nullptr, sceneArgs)) : L"";
                cameras += std::string(R"({"name":)") + wideJson(LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, cam))) +
                    R"(,"scene":)" + wideJson(sceneName) +
                    R"(,"id":)" + std::to_string(getId ? il.ReadValue<int>(getId, cam) : 0) +
                    R"(,"main":)" + (cam == mainCam ? "true" : "false") +
                    R"(,"targetTexture":)" + (getTarget && il.Invoke(getTarget, cam) ? "true" : "false") +
                    R"(,"depth":)" + (getDepth ? num(il.ReadValue<float>(getDepth, cam)) : "null") +
                    R"(,"cullingMask":)" + (getMask ? std::to_string(il.ReadValue<int>(getMask, cam)) : "null") +
                    R"(,"sceneCullingMask":)" + (il.mCameraSceneMask ? std::to_string(il.ReadValue<uint64_t>(il.mCameraSceneMask, cam)) : "null") +
                    R"(,"useOcclusionCulling":)" + (il.mCameraGetOcclusion ? (il.ReadBool(il.mCameraGetOcclusion, cam) ? "true" : "false") : "null") + "}";
            }
            if (pin) il.gcFree(pin);
        }
        cameras += "]";
        int totalLights = 0, activeLights = 0, dirLights = 0;
        std::string dirJson = "[]";
        if (lightClass && il.mFindObjectsOfType) {
            bool inactive = false;
            void* args[]{il.typeGetObject(il.classGetType(lightClass)), &inactive};
            if (auto* list = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr) {
                auto* pin = il.gcNew(list, true);
                auto* getType = il.classGetMethod(lightClass, "get_type", 0);
                auto* getInt = il.classGetMethod(lightClass, "get_intensity", 0);
                auto* getShad = il.classGetMethod(lightClass, "get_shadowStrength", 0);
                auto* getShadMode = il.classGetMethod(lightClass, "get_shadows", 0);
                auto* getBias = il.classGetMethod(lightClass, "get_shadowBias", 0);
                auto* getNormalBias = il.classGetMethod(lightClass, "get_shadowNormalBias", 0);
                auto* getNear = il.classGetMethod(lightClass, "get_shadowNearPlane", 0);
                auto* getEnabled = il.classGetMethod(lightClass, "get_isActiveAndEnabled", 0);
                auto* transform = il.FindClass("UnityEngine", "Transform");
                auto* getRotation = transform ? il.classGetMethod(transform, "get_rotation", 0) : nullptr;
                auto* goClass = il.FindClass("UnityEngine", "GameObject");
                auto* getTransform = goClass ? il.classGetMethod(goClass, "get_transform", 0) : nullptr;
                auto** items = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
                const auto count = std::min<uintptr_t>(il.arrayLength(list), 2048);
                totalLights = static_cast<int>(count);
                dirJson = "[";
                for (uintptr_t i = 0; i < count; ++i) {
                    if (!items[i]) continue;
                    ++activeLights;
                    if (getType && il.ReadValue<int>(getType, items[i], -1) == 1) {
                        const auto lname = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, items[i]));
                        const float intensity = getInt ? il.ReadValue<float>(getInt, items[i], NAN) : NAN;
                        const float shadow = getShad ? il.ReadValue<float>(getShad, items[i], NAN) : NAN;
                        auto* go = il.Invoke(il.mComponentGetGo, items[i]);
                        auto* lightTransform = go && getTransform ? il.Invoke(getTransform, go) : nullptr;
                        const auto rotation = lightTransform && getRotation ?
                            il.ReadValue<std::array<float,4>>(getRotation, lightTransform, {NAN,NAN,NAN,NAN}) :
                            std::array<float,4>{NAN,NAN,NAN,NAN};
                        if (dirLights++) dirJson += ",";
                        dirJson += std::string(R"({"name":)") + wideJson(lname) +
                            R"(,"enabled":)" + (getEnabled && il.ReadBool(getEnabled, items[i]) ? "true" : "false") +
                            R"(,"scene":)" + std::to_string(go ? il.ReadSceneHandle(go) : 0) +
                            R"(,"rotation":[)" + num(rotation[0]) + "," + num(rotation[1]) + "," + num(rotation[2]) + "," + num(rotation[3]) + "]" +
                            R"(,"intensity":)" + num(intensity) + R"(,"shadowStrength":)" + num(shadow) +
                            R"(,"shadowMode":)" + std::to_string(il.ReadValue<int>(getShadMode, items[i], -1)) +
                            R"(,"shadowBias":)" + num(il.ReadValue<float>(getBias, items[i], NAN)) +
                            R"(,"shadowNormalBias":)" + num(il.ReadValue<float>(getNormalBias, items[i], NAN)) +
                            R"(,"shadowNearPlane":)" + num(il.ReadValue<float>(getNear, items[i], NAN)) + "}";
                    }
                }
                dirJson += "]";
                if (pin) il.gcFree(pin);
            }
        }
        reply = std::string(R"({"ok":true,"result":{"camera":)") + camJson + R"(,"cameras":)" + cameras +
            R"(,"totalActiveLights":)" + std::to_string(activeLights) +
            R"(,"directionalLights":)" + dirJson + "}}";
    }
    const auto needed = static_cast<uint32_t>(reply.size() + 1);
    if (requiredBytes) *requiredBytes = needed;
    if (!response || capacity < needed) return GAKU_E_SIZE;
    std::memcpy(response, reply.c_str(), needed);
    return GAKU_OK;
}

static GakuStatus InvokeHeightCodeProbe(void*, const char*, uint32_t capacity,
    char* response, uint32_t* requiredBytes) {
    auto& st = State();
    std::lock_guard lock(st.mutex);
    const auto json = InspectHeightImplementation(st.il2cpp);
    const auto length = static_cast<uint32_t>(json.size() + 1);
    if (requiredBytes) *requiredBytes = length;
    if (!response || capacity < length) return GAKU_E_SIZE;
    std::memcpy(response, json.c_str(), length);
    return GAKU_OK;
}

static GakuStatus InvokeDepthCodeProbe(void*, const char*, uint32_t capacity,
    char* response, uint32_t* requiredBytes) {
    auto& st = State();
    std::lock_guard lock(st.mutex);
    const auto json = InspectHeightImplementation(st.il2cpp, true);
    const auto length = static_cast<uint32_t>(json.size() + 1);
    if (requiredBytes) *requiredBytes = length;
    if (!response || capacity < length) return GAKU_E_SIZE;
    std::memcpy(response, json.c_str(), length);
    return GAKU_OK;
}

static void RegisterStageTestTools(const GakuHostApi& host) {
    GakuAutoToolsRegistryV1 registry{};
    if (!host.queryService || host.queryService(host.hostContext, GAKU_SERVICE_AUTOTOOLS_REGISTRY,
        GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(registry), &registry) != GAKU_OK || !registry.registerTool) return;
    struct Tool { const char* name; const char* method; const char* description; const char* schema; };
    constexpr const char* empty = R"({"type":"object","properties":{},"additionalProperties":false})";
    const GakuAutoToolsToolDescV1 heightCodeProbe{
        GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
        "stage.inspect_native_height_code", "Read the native camera height implementation and field layout.", empty,
        GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeHeightCodeProbe, nullptr};
    registry.registerTool(registry.context, &heightCodeProbe);
    const GakuAutoToolsToolDescV1 depthCodeProbe{
        GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
        "stage.inspect_native_depth_code", "Read the native focus and volume-controller implementation.", empty,
        GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeDepthCodeProbe, nullptr};
    registry.registerTool(registry.context, &depthCodeProbe);
    const GakuAutoToolsToolDescV1 nativeCriProbe{
        GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
        "stage.inspect_native_cri", "Read native Live or imported CRI players and director clocks.", empty,
        GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeNativeCriProbe, nullptr};
    registry.registerTool(registry.context, &nativeCriProbe);
    const GakuAutoToolsToolDescV1 nativeMonitorProbe{
        GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
        "stage.inspect_monitor", "Read the native monitor director video and RawImage texture bindings.", empty,
        GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeNativeMonitorProbe, nullptr};
    registry.registerTool(registry.context, &nativeMonitorProbe);
    const GakuAutoToolsToolDescV1 liveSceneProbe{
        GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
        "stage.inspect_live_scene", "Read active main camera and lights in any scene including native Live.", empty,
        GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeLiveSceneProbe, nullptr};
    registry.registerTool(registry.context, &liveSceneProbe);
    const GakuAutoToolsToolDescV1 actorProbe{
        GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
        "stage.inspect_actor_parameters", "Read actor pose, IK and prop constraints. Select an actor ID to page all skeleton transforms.",
        R"({"type":"object","properties":{"liveSample":{"type":"boolean"},"actor":{"type":"integer"},"offset":{"type":"integer","minimum":0},"limit":{"type":"integer","minimum":0,"maximum":128}},"additionalProperties":false})",
        GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeStageActorProbe, nullptr};
    registry.registerTool(registry.context, &actorProbe);
    const GakuAutoToolsToolDescV1 faceProbe{
        GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
        "stage.face_probe", "Compare face weights before Timeline evaluation, after evaluation and after the native actor update.",
        R"({"type":"object","properties":{"actor":{"type":"integer"},"frames":{"type":"integer","minimum":1,"maximum":180}},"additionalProperties":false})",
        GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeStageFaceProbe, nullptr};
    registry.registerTool(registry.context, &faceProbe);
    const GakuAutoToolsToolDescV1 lightingProbe{
        GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
        "stage.lighting_probe", "Capture actor lighting and shadow volume blend by Unity render frame on Stage or the native camera.",
        R"({"type":"object","properties":{"action":{"type":"string","enum":["start","read","stop"]},"nativeCamera":{"type":"boolean"},"watchSpotlights":{"type":"boolean"},"fixtureMode":{"type":"string","enum":["baseline","inventory","visibleLights","bloomOff","omit","only","fiveLightsOff","otherLightsOff","customOff"]},"otherFixtureIds":{"type":"array","items":{"type":"integer"},"maxItems":512},"scene":{"type":"integer"},"fixture":{"type":"integer","minimum":0,"maximum":4},"frames":{"type":"integer","minimum":1,"maximum":360},"offset":{"type":"integer","minimum":0},"limit":{"type":"integer","minimum":0,"maximum":16}},"required":["action"],"additionalProperties":false})",
        GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeStageLightingProbe, nullptr};
    registry.registerTool(registry.context, &lightingProbe);
    for (const auto& tool : {
        GakuAutoToolsToolDescV1{GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
            "stage.swing_probe_start", "Observe a bound actor’s pose before and after the timeline, physics and placement.",
            R"({"type":"object","properties":{"actor":{"type":"integer"},"from":{"type":"number","minimum":0},"to":{"type":"number"},"maxFrames":{"type":"integer","minimum":1,"maximum":360}},"required":["actor","from","to"],"additionalProperties":false})",
            GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeStageSwingProbe<SwingProbeOperation::Start>, nullptr},
        GakuAutoToolsToolDescV1{GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
            "stage.swing_probe_read", "Read Swing sample counts, status and an optional page of pose samples.",
            R"({"type":"object","properties":{"offset":{"type":"integer","minimum":0},"limit":{"type":"integer","minimum":0,"maximum":16}},"additionalProperties":false})",
            GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeStageSwingProbe<SwingProbeOperation::Read>, nullptr},
        GakuAutoToolsToolDescV1{GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
            "stage.swing_probe_stop", "Stop observing Swing; retain already captured rows.", empty,
            GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeStageSwingProbe<SwingProbeOperation::Stop>, nullptr}}) {
        registry.registerTool(registry.context, &tool);
    }
    constexpr const char* package = R"({"type":"object","properties":{"fileName":{"type":"string","maxLength":255}},"required":["fileName"],"additionalProperties":false})";
    for (const auto& tool : {
        GakuAutoToolsToolDescV1{GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
            "stage.external_select", "Select an installed external stage bundle.",
            package, GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeExternalPackageTool<false>, nullptr},
        GakuAutoToolsToolDescV1{GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
            "stage.mount_external", "Mount an installed external stage in photography; poll stage.status for completion.",
            package, GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeExternalPackageTool<true>, nullptr}
    }) registry.registerTool(registry.context, &tool);
    for (const auto& tool : {
        Tool{"stage.external_cues","stage.external.cues","Read the external stage prop and visibility timeline.",empty},
        Tool{"stage.external_materials","stage.external.materialStatus","Read external stage material slots, receivers and applied layers.",
            R"({"type":"object","properties":{"stageId":{"type":"string"}},"required":["stageId"],"additionalProperties":false})"},
        Tool{"stage.external_play","stage.external.playPackage","Play the complete installed show selected by stage.json.",package},
        Tool{"stage.external_transport","stage.external.transport","Control playback of an external show.",
            R"({"type":"object","properties":{"operation":{"type":"string","enum":["play","seek","follow","effects"]},"suppressCostumeShadow":{"type":"boolean"},"shadows":{"type":"boolean"},"size":{"type":"number","minimum":0.1,"maximum":3},"value":{"type":"boolean"},"seconds":{"type":"number","minimum":0}},"required":["operation"],"additionalProperties":false})"},
        Tool{"stage.external_packages", "stage.packages.list", "List external stage bundles and the selected package.", empty},
        Tool{"stage.mount_meni_geometry", "stage.mountMeniGeometry", "Load the Meni stage geometry in photography.", empty},
        Tool{"stage.mount_native", "stage.mountNative", "Load a prepared internal Live stage by asset ID.",
            R"({"type":"object","properties":{"id":{"type":"string"},"version":{"type":"string"}},"required":["id"],"additionalProperties":false})"},
        Tool{"stage.native_transport", "stage.native.transport", "Play, pause or seek the current Roar stage tracks.",
            R"({"type":"object","properties":{"operation":{"type":"string","enum":["play","seek","seekMusic"]},"value":{"type":"boolean"},"seconds":{"type":"number"},"examMusic":{"type":"string"}},"required":["operation"],"additionalProperties":false})"},
        Tool{"stage.performance_set", "stage.performance.set", "Assign an existing photography actor or control the preset camera.",
            R"({"type":"object","properties":{"target":{"type":"string","enum":["nativePhysicsClock","windComparisonMute","actorWind","actor","venueActor","hifActor","virtualActorEffect","camera","cameraZoom","cameraDepth","cameraHeightCm","cameraMagnification","cameraFocusM","cameraBlur","cameraFineReset","cameraDepthDeduplicate","cameraBokehBudget","cameraLetterbox","freezePausedHead","stagePupils","placement","actorRigDiagnostic","actorFace","actorInitialResetComparison","actorFirstEvaluation","vocalVersion","examMusic","autoVocalActor","hideUnboundActors","actorProportion","modelScale","actorProps","actorDropProp","actorSweat","nativeCameraHeight"]},"slot":{"type":"integer","minimum":0,"maximum":2},"actor":{"type":"integer"},"face":{"type":"string"},"version":{"type":"string"},"operation":{"type":"string","enum":["motion","mark","follow","offset","play","seek"]},"value":{"type":["number","boolean"]},"authored":{"type":"boolean"},"enabled":{"type":"boolean"},"x":{"type":"number"},"y":{"type":"number"},"z":{"type":"number"},"yaw":{"type":"number"},"followLayout":{"type":"boolean"},"reset":{"type":"boolean"},"skip":{"type":"boolean"}},"required":["target"],"additionalProperties":false})"},
        Tool{"stage.frameRate", "stage.frameRate", "Save the maximum frame rate for the mounted Stage.",
            R"({"type":"object","properties":{"mode":{"type":"string","enum":["game","60","30","90","120","144","165","240"]},"ssaa":{"type":"integer","minimum":0,"maximum":2},"fsr":{"type":"integer","minimum":0,"maximum":4},"fsrSharp":{"type":"integer","minimum":0,"maximum":100},"physics":{"type":"integer","minimum":0,"maximum":3},"hz":{"type":"integer","minimum":15,"maximum":240},"wind":{"type":"integer","minimum":0,"maximum":2},"percent":{"type":"integer","minimum":0,"maximum":200},"warm":{"type":"boolean"},"interpolate":{"type":"boolean"}},"required":["mode"],"additionalProperties":false})"},
        Tool{"stage.antialiasing", "stage.antialiasing", "Save the anti-aliasing preference for Stage cameras.",
            R"({"type":"object","properties":{"mode":{"type":"string","enum":["game","none","fxaa","smaa","taa"]}},"required":["mode"],"additionalProperties":false})"},
        Tool{"stage.render_settings", "stage.console.settings", "Toggle a Stage render option or track for comparison.",
            R"({"type":"object","properties":{"key":{"type":"string","enum":["track","lightingGroup","gobo02Track","actorProps","actorSweat","subtitles","subtitleOverlay","recoverStageCasters","nativeOcclusionTest","campusCartLight"]},"value":{"type":"boolean"},"track":{"type":"integer","minimum":0,"maximum":7}},"required":["key","value"],"additionalProperties":false})"},
        Tool{"stage.cache_prepare", "stage.cache.prepare", "Prepare one installed Stage timeline from native cache.",
            R"({"type":"object","properties":{"id":{"type":"string"},"version":{"type":"string"}},"required":["id"],"additionalProperties":false})"},
        Tool{"stage.cache_check", "stage.cache.check", "Verify the game cache for installed Stage dependencies.", empty},
        Tool{"stage.cache_repair", "stage.cache.repair", "After user approval of count and missingBytes, submit the confirmation from the completed stage.cache.check.",
            R"({"type":"object","properties":{"confirmation":{"type":"string"}},"required":["confirmation"],"additionalProperties":false})"},
        Tool{"stage.cache_status", "stage.cache.status", "Read game-cache check and repair results.", empty},
        Tool{"stage.movie", "stage.movie", "Start or stop a Stage capture.",
            R"({"type":"object","properties":{"op":{"enum":["start","stop"]},"fps":{"type":"integer"},"offline":{"type":"boolean"},"fast":{"type":"boolean"},"bars":{"type":"boolean"},"lyrics":{"type":"boolean"},"clean":{"type":"boolean"},"syncPlay":{"type":"boolean"},"audio":{"type":"boolean"},"audioCodec":{"enum":["aac","alac"]},"audioKbps":{"enum":[128,192,256,320]},"rateControl":{"enum":["quality","target","cbr","vbr","cq"]},"bitrateMbps":{"type":"integer","minimum":1,"maximum":200},"nvencP7":{"type":"boolean"},"lightSharpen":{"type":"boolean"},"peakMbps":{"type":"integer","minimum":1,"maximum":200},"customCq":{"type":"integer","minimum":1,"maximum":51},"format":{"enum":["mp4","mkv","mov"]},"range":{"type":"boolean"},"inPoint":{"type":"number"},"outPoint":{"type":"number"},"encoder":{"type":"string"},"size":{"type":"string"}},"required":["op"],"additionalProperties":false})"},
        Tool{"stage.movie_status", "stage.movie.status", "Read recording status and last capture fault.", empty},
        Tool{"stage.status", "stage.status", "Read current Stage mount status.", empty},
        Tool{"stage.unmount", "stage.unmount", "Unload the Stage scene and restore the photography background.", empty}
    }) {
        const GakuAutoToolsToolDescV1 description{
            GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
            tool.name, tool.description, tool.schema,
            GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeStageTestTool, const_cast<char*>(tool.method)};
        registry.registerTool(registry.context, &description);
    }
}

static uint32_t ReleaseStagePerformance(uint32_t mask) noexcept {
    using namespace PerformanceHandoff;
    auto& st = State();
    if (!Valid(mask) || st.il2cpp.runtimeThread.load() != GetCurrentThreadId()) return 0;
    try {
        std::unique_lock lock(st.mutex, std::try_to_lock);
        if (!lock || st.exportingOffline) return 0;
        auto& il = st.il2cpp;
        if (mask & Camera) {
            st.freeCameraRequest.reset();
            if (st.freeCamera.SuspendsPreset()) st.freeCamera.Close();
            if (st.show.view.camera) st.show.ReleaseCamera(il);
            if (st.roarPerformance.StageCameraOutput() || st.roarPerformance.CameraActive())
                st.roarPerformance.ReleaseCamera(il);
            st.performanceCamera = false;
            st.ReleaseMotionCamera();
            if (st.prerender.Pending()) st.prerender = {};
        }
        if (mask & Pose) {
            st.requestMotionPose = false;
            st.motionOwnsActorPose = st.poseYielded = true;
            if (st.roarPerformance.ActorReady() || st.roarPerformance.VirtualReleasePending()) {
                st.roarPerformance.ReleaseActorWriters(il, true);
                st.roarPerformance.TickActorVisibility(il, false);
                if (st.roarPerformance.ActorsActive() || st.roarPerformance.VirtualReleasePending()) mask &= ~Pose;
            }
            st.performanceCast = {};
            st.hifActor.autoCastPending = false;
            st.liveCast.pending=false;
            st.hifActor.playing = false;
        }
        return mask;
    } catch (...) { return 0; }
}

static GakuStatus StageActivate(const GakuHostApi* host, void** pluginState) {
    if (!pluginState) return GAKU_E_INVALID_ARGUMENT;
    InitDirectories(g_selfModule);
    if (host) OfferLegacyCleanup(State().pluginsDir);
    if (host) {
        State().host = *host;
        // Resolve lazily on the Unity thread when an external actor enters
        // the cast. Older Actors plugins simply omit the size control.
        State().roarPerformance.SetExternalScaleReader(&State().host, [](void* context, int controller) -> float {
            const auto& h = *static_cast<const GakuHostApi*>(context);
            GakuActorsModelScaleV1 api{};
            if (!h.queryService ||
                h.queryService(h.hostContext, GAKU_SERVICE_ACTORS_MODEL_SCALE, 1, sizeof(api), &api) != GAKU_OK ||
                api.abiVersion != 1 || api.structSize < sizeof(api) || !api.readBase) return 0.f;
            return api.readBase(api.context,controller);
        });
        State().freeCamera.Init(*host);
        State().packages.Init(State().pluginsDir, *host);
    }
    if (host && host->queryService) {
        GakuLogService svc{};
        if (host->queryService(host->hostContext, GAKU_SERVICE_LOG, 1u, sizeof(svc), &svc) == GAKU_OK && svc.write) {
            auto& st = State();
            st.logService = svc;
            st.hasLogService = true;
            const auto activation = std::string("[GakuStage] Activated v") + kPluginVersion;
            svc.write(svc.context, GAKU_LOG_INFO, activation.c_str());
        }
    }
    if (host && host->registerService) {
        const GakuStageCaptureServiceV1 capture{GAKU_STAGE_CAPTURE_VERSION,sizeof(GakuStageCaptureServiceV1),CaptureCommand,CaptureUpdate};
        host->registerService(host->hostContext,GAKU_STAGE_CAPTURE_SERVICE,sizeof(capture),&capture);
        const GakuStageCaptureServiceV2 capture2{GAKU_STAGE_CAPTURE_VERSION_V2,sizeof(GakuStageCaptureServiceV2),CaptureCommandV2,CaptureUpdateV2};
        host->registerService(host->hostContext,GAKU_STAGE_CAPTURE_SERVICE_V2,sizeof(capture2),&capture2);
        const PerformanceHandoff::Service handoff{1, sizeof(PerformanceHandoff::Service), ReleaseStagePerformance};
        host->registerService(host->hostContext, PerformanceHandoff::Stage, sizeof(handoff), &handoff);
        const ActorAOFilter filter{1,sizeof(ActorAOFilter),FilterHiddenActorAO};
        host->registerService(host->hostContext,"gakustage.actor-ao/v1",sizeof(filter),&filter);
        const GakuStageSceneOwnershipV1 ownership{1, sizeof(GakuStageSceneOwnershipV1), OwnsPhotographyBackground};
        host->registerService(host->hostContext, kGakuStageSceneOwnershipService, sizeof(ownership), &ownership);
        host->registerService(host->hostContext, "gakustage.web-panel/v1",
            sizeof(GakuWebPanelServiceV1), &g_webPanelService);
        host->registerService(host->hostContext, "gakustage.service/v1",
            sizeof(GakuStageServiceV1), &g_service);
    }
    if (host) RegisterStageTestTools(*host);
    *pluginState = &State();
    return GAKU_OK;
}

static void StageRuntimeReady(void*) {
    auto& st = State();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.freeCamera.Runtime(st.host);
    Swing::BindHost(st.host);
    const bool ok = st.il2cpp.Resolve();
    if (ok && st.hasLogService) InspectExamContract(st.il2cpp,st.logService);
    if (st.hasLogService) {
        st.logService.write(st.logService.context, ok ? GAKU_LOG_INFO : GAKU_LOG_WARNING,
            ok ? "[GakuStage] IL2CPP runtime resolved successfully." : "[GakuStage] IL2CPP runtime resolve failed.");
    }
}

static void RestoreOriginalEnvironment(StageRuntimeState& st) {
    st.originalEnvironmentLighting.Apply(st.il2cpp, false);
    st.originalEnvironmentLighting.Reset(st.il2cpp);
    st.originalActorLighting.Apply(st.il2cpp, false);
    st.originalActorLighting.Reset(st.il2cpp);
    st.originalBackgroundColliders.Apply(st.il2cpp, false);
    st.originalBackgroundColliders.Reset(st.il2cpp);
    st.originalBackgroundCollidersReady = false;
    st.originalEnvironmentLightingReady = false;
    st.liveBackground.End(st.il2cpp);
    st.liveShadows.Clear(st.il2cpp);
    st.originalEnvironmentScene = 0;
    st.originalPhotographyOwnerScene = 0;
}

static void StageActorTick(void*, void* controller, float) {
    auto& st = State();
    std::unique_lock lock(st.mutex, std::try_to_lock);
    if(!lock.owns_lock()) return;
    auto& free=st.freeCamera;
    if(free.active && !free.usingShared && free.mode && controller && st.il2cpp.ready){
        auto& il=st.il2cpp;
        static auto* actor=il.FindClass("Campus.Common","CampusActorController");
        static auto* tr=il.FindClass("UnityEngine","Transform");
        static auto* bone=actor?il.classGetMethod(actor,"GetHumanBodyBoneTransform",1):nullptr;
        static auto* index=actor?il.classGetMethod(actor,"get_index",0):nullptr;
        static auto* position=tr?il.classGetMethod(tr,"get_position",0):nullptr;
        if(bone && position && (!index || il.ReadValue<int>(index,controller)==0)){
            int head=10;
            void* args[]{&head};
            if(auto* transform=il.Invoke(bone,controller,args)){
                auto pt=il.ReadValue<StageFreeCamera::Vec>(position,transform,{NAN,NAN,NAN});
                if(std::isfinite(pt[0]) && std::isfinite(pt[1]) && std::isfinite(pt[2])){
                    free.head=pt;
                    free.headAt=GetTickCount64();
                }
            }
        }
    }
    if(st.motionOwnsActorPose) return;
    if(st.sourceKind==GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE && !st.meniFollow && st.mountStatus==GAKU_STAGE_STATUS_LOADED){
        if(controller) st.show.Reapply(st.il2cpp,controller,st.timeSeconds);
        return;
    }
    if(!st.roarPerformance.ActorsActive()) return;
    const bool paused = !(st.roarPerformance.HifActorReady() && !st.hifActor.follow
        ? st.hifActor.playing : st.roarPlaying);
    st.roarPerformance.AfterNativeActorUpdate(st.il2cpp, controller, paused, st.freezePausedHead, st.performanceStagePupils);
}

static GakuStageMotionInputV1 FindStageMotionInput(const GakuHostApi& host) {
    GakuStageMotionInputV1 service{};
    if (host.queryService && host.queryService(host.hostContext, kGakuStageMotionInputService,
            kGakuStageMotionInputVersion, sizeof(service), &service) == GAKU_OK &&
        service.abiVersion == kGakuStageMotionInputVersion && service.structSize >= sizeof(service))
        return service;
    return {};
}

// Match the existing BeginCameraRendering hook ABI. Never wait for the
// panel or perform Unity work on a foreign thread.
struct MovieRenderHook {
    using Callback=void(*)(void*,void*,void*);
    inline static Callback original{};
    inline static std::atomic<DWORD> thread{};
    inline static thread_local bool inside{};
    struct Scope {
        bool previous{inside};
        Scope(){inside=true;}
        ~Scope(){inside=previous;}
    };
    GakuHookService hooks{};
    void* target{};
    void* reserved{};
    bool attempted{};
    static void End(void* context,void* camera,void* method){
        if(original)original(context,camera,method);
        if(inside || thread.load(std::memory_order_acquire)!=GetCurrentThreadId())return;
        Scope guard;
        auto& st=State();
        std::unique_lock lock(st.mutex,std::try_to_lock);
        if(lock && !st.captureShutdown) st.movie.AfterRender(st.il2cpp,st.roarPerformance,camera);
    }
    void Update(StageRuntimeState& st){
        if(!st.movie.WantsRender()){
            Close();return;
        }
        if(!target && !attempted && reserved){
            attempted=true;
            if(ReacquireCaptureHook(hooks,reserved,reinterpret_cast<void*>(&End),
                                   reinterpret_cast<void*>(original)))target=reserved;
        }else if(!target && !attempted && st.il2cpp.ready){
            attempted=true;
            auto& il=st.il2cpp;
            for(auto name:{"RenderPipelineManager","RenderPipeline"}){
                auto* type=il.FindClass("UnityEngine.Rendering",name);
                auto* m=type?il.FindMethodWithParams(type,"EndCameraRendering",2,"ScriptableRenderContext","Camera"):nullptr;
                auto* addr=m?*static_cast<void**>(m):nullptr;
                auto& host=st.host;
                if(!addr || !host.queryService || host.queryService(host.hostContext,GAKU_SERVICE_HOOKS,
                    1,sizeof(hooks),&hooks)!=GAKU_OK || !hooks.acquire || !hooks.release)continue;
                if(hooks.acquire(hooks.context,addr,reinterpret_cast<void*>(&End),
                    reinterpret_cast<void**>(&original))==GAKU_OK){target=reserved=addr;break;}
            }
        }
        st.movie.SetRenderHook(target!=nullptr);
        if(target)thread.store(GetCurrentThreadId(),std::memory_order_release);
    }
    void Close(){
        thread.store(0);
        if(target && hooks.release(hooks.context,target)==GAKU_OK)target=nullptr;
        attempted=false;
    }
};
static MovieRenderHook movieRenderHook;

// Declared after the state lock so early returns also close the interval.
struct StageTickTrace {
    StageRuntimeState& st;
    StallSample& sample;
    float before;
    std::uint64_t frames, writes;
    ~StageTickTrace() {
        auto& p=st.roarPerformance;
        const auto end=GetTickCount64();
        st.lastStageFrames=p.StageRenderFrames();
        st.lastStageWrites=p.CameraRenderWrites();
        if (!sample.Finish(end, !st.activeStageId.empty()) ||
            !st.hasLogService || !st.logService.write) return;
        const auto begin=p.CameraBeginMs(), finish=p.CameraEndMs();
        const bool observed=begin && begin>=sample.start-sample.outside &&
            finish>=begin && finish<=sample.start;
        char line[640]{};
        std::snprintf(line,sizeof(line),
            "[GakuStage] stall stage=%.120s t=%.3f->%.3f outsideTickMs=%llu tickMs=%llu "
            "largestTickPhase=%s phaseMs=%llu renders=%llu->%llu writes=%llu->%llu "
            "cameraCallbackMs=%lld afterCameraMs=%lld shot=%d grace=%d playing=%d offline=%d thread=%lu",
            st.activeStageId.c_str(),before,st.timeSeconds,sample.outside,end-sample.start,
            sample.phase,sample.longest,frames,p.StageRenderFrames(),writes,p.CameraRenderWrites(),
            observed ? static_cast<long long>(finish-begin) : -1LL,
            observed ? static_cast<long long>(sample.start-finish) : -1LL,
            p.CameraShot(),int(p.CameraRecoveryPending()),int(st.roarPlaying),
            int(st.exportingOffline),GetCurrentThreadId());
        st.logService.write(st.logService.context,GAKU_LOG_WARNING,line);
    }
};

static void StageTick(void*, float deltaTime) {
    using TickClock = std::chrono::steady_clock;
    const auto tickEntered = TickClock::now();
    const auto stallEntry = GetTickCount64();
    double visibilityMs = 0;
    MovieRenderHook::Scope guard;
    auto& st = State();
    std::unique_lock<std::mutex> lock(st.mutex);
    if(st.captureShutdown)return;
    auto& stall=st.stall;
    stall.Begin(stallEntry);
    stall.Mark("lock",GetTickCount64());
    StageTickTrace trace{st,stall,st.timeSeconds,st.lastStageFrames,st.lastStageWrites};
    st.il2cpp.runtimeThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    auto now = GetTickCount64();
    if(st.il2cpp.ready){
        st.frameRate.upscaler.Update(st.il2cpp,st.frameRate.fsr,st.mountStatus==GAKU_STAGE_STATUS_LOADED,st.exportingOffline||st.movie.Offline(),now);
        if(st.exportingOffline&&st.movie.Offline()&&st.frameRate.fsr.ssaa&&!st.frameRate.upscaler.SampleReady(st.frameRate.fsr))
            st.movie.FailOffline("超采样倍率被改写，离线导出已停止。");
        st.roarPerformance.ConfigureSwing(st.frameRate.physics);
        const int cap=st.frameRate.Tick(st.il2cpp,st.mountStatus==GAKU_STAGE_STATUS_LOADED,now,
            st.roarPerformance.NeedsSwingFallback(),st.exportingOffline);
        if(cap)lock.unlock();
        StageFrameCap::Pace(cap);
        if(cap){lock.lock();if(st.captureShutdown)return;now=GetTickCount64();}
    }
    movieRenderHook.Update(st);
    st.movie.SetOverlayReader([](const MovieSettings& settings){
        const auto& st=State();
        MovieOverlay layer;
        if(settings.bars)layer.aspect=st.roarPerformance.PresetNativeWideAspect();
        if(settings.lyrics){
            const auto original=SubtitleAt(st,true);
            layer.original=SubtitleDisplayText(original);
            if(st.subtitleChineseEnabled)layer.chinese=SubtitleDisplayText(SubtitleTranslation(st,original));
            layer.jp=st.subtitleOriginalStyle;
            layer.zh=st.subtitleChineseStyle;
            layer.font=std::filesystem::path(st.assetsDir)/L"gkamsZHFontMIX.otf";
        }
        return layer;
    });
    // A newly admitted CRI graphic can report a valid material before the
    // texture contains it. Re-render that exact native pose before encoding.
    bool settleVideo=false;
    bool awaitingPose=false;
    if (st.exportingOffline && st.movie.Offline() && st.roarPlaying && !st.startGate.pending) {
        // Resume may fall after Unity's graph update. Do not encode the parked
        // pose a second time in the next output slot.
        if (std::exchange(st.checkResumedPose,false) && st.roarPerformance.CameraActive()) {
            const double pose=st.roarPerformance.OutputPoseTime();
            awaitingPose=st.timeSeconds-pose>.5/st.movie.OfflineRate();
        }
        const auto& movies=st.roarPerformance.BackgroundMovies();
        const int player=movies.Selected();
        if (player!=st.capturePlayer) {
            st.capturePlayer=player;
            st.captureWait=0;
            st.captureStamp=st.roarTimeline.MasterTime(st.il2cpp);
            settleVideo=player>=0 && StageStartGate::Matches(st.captureStamp,st.timeSeconds);
        } else if (player>=0 && st.captureWait && !movies.Submitted(st.il2cpp,player)) {
            if(st.captureWait>=30) st.movie.FailOffline("背景视频未能提交首帧。");
            else settleVideo=true;
        }
        if (settleVideo) ++st.captureWait;
        else st.captureWait=0;
    } else { st.capturePlayer=-1; st.captureWait=0; st.checkResumedPose=false; }
    stall.Mark("frameSetup",GetTickCount64());
    if(!settleVideo && !awaitingPose)
        st.movie.Tick(st.host,st.activeStageId,st.mountStatus==GAKU_STAGE_STATUS_LOADED,&st.il2cpp,&st.roarPerformance,st.hasLogService?&st.logService:nullptr);
    if(st.movie.Offline() && st.performanceAudioVersion!=st.movie.Vocal())st.movie.FailOffline("音源已切换，离线导出结束。");
    if(st.exportingOffline && !st.movie.Offline()){
        st.frameRate.RestoreScale(st.il2cpp);
        st.exportingOffline=false;
        if(CanSyncNative(st))SetNativePlaying(st,false);
        st.frameRate.Tick(st.il2cpp,st.mountStatus==GAKU_STAGE_STATUS_LOADED,now,
            st.roarPerformance.NeedsSwingFallback());
        if(st.hasLogService && st.logService.write)
            st.logService.write(st.logService.context,GAKU_LOG_INFO,("[GakuStage] offline restored step="+std::to_string(st.frameRate.CaptureStep())).c_str());
    }
    if(st.movie.TakePlayRequest()){
        if(st.movie.Offline()){
            if(st.frameRate.fsr.ssaa)st.frameRate.upscaler.check=0;
            st.frameRate.upscaler.Update(st.il2cpp,st.frameRate.fsr,true,true,now);
            if(st.frameRate.fsr.ssaa&&!st.frameRate.upscaler.SampleReady(st.frameRate.fsr))
                st.movie.FailOffline("无法确认超采样倍率，请检查帧率与画质设置。");
            else if(!st.frameRate.fsr.ssaa&&st.frameRate.upscaler.pin)st.movie.FailOffline("FSR 设置恢复失败。");
            else if(!CanSyncNative(st) || st.roarPlaying || std::abs(st.timeSeconds-st.movie.OfflineTime())>.00051f || !st.frameRate.BeginOffline(st.movie.OfflineRate()))
                st.movie.FailOffline("无法在入点启用 Unity 固定时间步长。");
            else {
                st.exportingOffline=true;
                if(!st.frameRate.fsr.ssaa)st.frameRate.ScaleForExport(st.il2cpp,st.movie.OfflineScale());
                if(st.hasLogService && st.logService.write)
                    st.logService.write(st.logService.context,GAKU_LOG_INFO,("[GakuStage] offline start step="+std::to_string(st.frameRate.CaptureStep())+" scale="+std::to_string(st.frameRate.fsr.ssaa?st.frameRate.fsr.SampleScale():st.frameRate.ExportScale())).c_str());
                SetNativePlaying(st,true);
            }
        }else if(CanSyncNative(st))SetNativePlaying(st,true);
        else if(CanSyncExternal(st))SetExternalPlaying(st,true);
        else st.movie.CancelPlayRequest();
    }
    st.photo.Tick(st.host,st.il2cpp,st.roarPerformance,st.activeStageId,st.mountStatus==GAKU_STAGE_STATUS_LOADED);
    if(st.motionCapture.Busy()){
        if(st.motionCapture.Offline() && StageNeedsClock(st))
            st.motionCapture.FailFrame("Stage 已开始播放，Motion 离线导出已停止。");
        st.motionCapture.Tick(st.host,st.il2cpp,st.roarPerformance,st.hasLogService?&st.logService:nullptr);
    }
    if(!st.movie.Busy() && !st.motionCapture.Busy() && !st.photo.Busy())StagePresent::Instance().ReleaseIdle();
    EngineLiveTransport::ClockScope liveClock(st.exportingOffline);
    ++st.stageTicks;
    const bool measureRender = st.roarPerformance.CameraActive() && st.roarPerformance.CanCountStageRenderFrames();
    if (st.measureStageRender != measureRender) {
        st.measureStageRender = measureRender;
        st.liveFrameRate = {};
    }
    st.liveFrameRate.Update(now, measureRender ? st.roarPerformance.StageRenderFrames() : st.stageTicks);

    const bool measureCamera = st.roarPerformance.CameraActive() && st.performanceCamera;
    if (st.measureCameraSamples != measureCamera) {
        st.measureCameraSamples = measureCamera;
        st.cameraFrameRate = {};
    }
    if (measureCamera) st.cameraFrameRate.Update(now, st.roarPerformance.CameraPoseSamples());

    st.roarPerformance.ExpireFixtureIsolation();
    if (!st.il2cpp.ready) {
        if (st.il2cpp.initialized && st.mountStatus == GAKU_STAGE_STATUS_LOADING) {
            st.mountStatus = GAKU_STAGE_STATUS_FAILED;
            st.timelineMemory.reset();
            st.enabled = false;
            st.ownsPhotographyBackground.store(false);
        }
        return;
    }
#ifdef GAKUSTAGE_EXAM_OBSERVE
    static ExamRuntimeObservation examObservation;
    if (st.hasLogService) examObservation.Tick(st.il2cpp,st.logService,st.mountStatus==GAKU_STAGE_STATUS_LOADED);
#endif
    if (st.examAudio.Pending()) {
        auto* audioLog=st.hasLogService ? &st.logService : nullptr;
        st.examAudio.Request(st.il2cpp,st.examMusic,audioLog);
        if (st.examAudio.Poll(st.il2cpp,audioLog)) st.ResetMusicClock();
    }
    if (!st.exportingOffline) st.resourceVersion.Tick(st.il2cpp, now);
    if (!st.exportingOffline && !st.movie.Busy() && !st.photo.Busy() && !st.motionCapture.Busy() &&
        st.mountStatus!=GAKU_STAGE_STATUS_LOADING && !st.awaitingOriginal && !st.cacheRepair.Preparing() &&
        !st.initialAudioDownload && !st.cachedAudioPending && !st.pendingVocal && !st.requestedVocalVersion &&
        !st.vocalCut.Active())
        st.coverUpdates.Tick(st.il2cpp,st.resourceVersion,st.uiDir,now,st.hasLogService?&st.logService:nullptr);
    st.cacheRepair.Tick(st.il2cpp);
    if (st.awaitingOriginal && !st.cacheRepair.Preparing()) {
        auto request=std::move(*st.awaitingOriginal);
        st.awaitingOriginal.reset();
        if (!MountNativeStageLocked(false,request.id.c_str(),request.version)) {
            if (!st.enabled) st.mountStatus=GAKU_STAGE_STATUS_FAILED;
            if (st.hasLogService && st.logService.write)
                st.logService.write(st.logService.context,GAKU_LOG_WARNING,
                    "[GakuStage] Original Live preparation failed. No prepared bundle was substituted.");
        }
    }
    const auto repairMount = [&st](const LiveBundleMountRunner& runner, bool start) {
        if (start && !st.cacheRepair.Start(st.assetsDir, st.pluginsDir, true, {}, &runner.repairEntries)) return -2;
        return st.cacheRepair.MountProgress();
    };
    auto input = ReadStagePhotography(st.il2cpp, st.runner.mountedSceneHandle,
        st.roarRunner.mountedSceneHandle, st.runner.step == LiveBundleMountRunner::Step::LoadingScene ||
        !st.runner.pendingBundlePath.empty(), st.externalOwnerScene, st.runner.expectedBackground);
    st.outsidePhotography = input.activeScene && !input.photography;
#ifdef GAKUSTAGE_EXAM_TRIAL
    static ExamPhotoTrial trial;
    if (st.hasLogService && st.logService.write) trial.Tick(st.il2cpp,st.logService,
        input.photography && input.backgroundScene && st.mountStatus==0 ? input.ownerScene : 0);
#endif
    auto& free = st.freeCamera;
    auto& il=st.il2cpp;
    const int owner=input.photography ? input.ownerScene : input.activeScene;
    if (st.freeCameraRequest) {
        const bool enable=*st.freeCameraRequest;
        st.freeCameraRequest.reset();
        if (!enable) free.Close();
        else if (!free.lease) {
            auto* visible=st.show.output.Visible()?st.show.output.Output(il):st.roarPerformance.RenderCamera(il);
            const bool captured=free.Read(visible,free.seed);
            if(st.show.view.camera) st.show.ReleaseCamera(il);
            if(st.roarPerformance.StageCameraOutput() || st.roarPerformance.CameraActive())
                st.roarPerformance.ReleaseCamera(il);
            st.ReleaseMotionCamera();
            free.Begin(owner,now,captured);
        }
    }
    free.Tick(owner,now);
    // Restore the borrowed camera before a new output camera copies its URP settings.
    if (!st.show.output.Visible() && !st.roarPerformance.StageCameraOutput())
        st.antialiasing.Tick(il,free.active ? free.leasedCamera : nullptr,now);
    const bool suspended=free.SuspendsPreset();
    if(st.presetCameraSuspended && !suspended && st.performanceCamera) st.requestMotionCamera=true;
    st.presetCameraSuspended=suspended;
    PhotographyHandoff handoff;
    if (input.photography) handoff.Read(FindStageMotionInput(st.host), input.ownerScene);
    const auto motion = !handoff.failure && handoff.sample.photography && handoff.sample.ownerScene == input.ownerScene
        ? handoff.sample : GakuStageMotionInput{};
    if(st.sourceKind==GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE && input.primaryActor && motion.primaryActor) input.primaryActor=motion.primaryActor;
    if (input.photography) st.ClaimMotion();
    st.motionOwnsActorPose = st.poseYielded || (!st.pairedMotion && motion.hasMotion &&
        (motion.playing || motion.playbackSeconds > 0.f || motion.trackCamera));
    struct StageMountContext {
        meni::GeometryRuntime& runtime;
        const StagePhotographyInput& input;
        StageRuntimeState& state;
        GakuLogService* log;
    } mountContext{st.meniGeometry, input, st, st.hasLogService ? &st.logService : nullptr};
    const bool venueTransition = st.runner.venue.AllowsVacancy(input.ownerScene);
    const bool opening = !st.runner.pendingBundlePath.empty() && !st.externalOwnerScene && !venueTransition;
    bool handoffExpired = false;
    if (opening && input.photography) {
        if (!st.motionHandoffStarted) {
            st.motionHandoffStarted = now;
            LiveBundleMountRunner::TraceScenes(il, mountContext.log, input.ownerScene, input.activeScene);
            st.nextRoomProbe = 0;
        }
        const auto elapsed = now - st.motionHandoffStarted;
        // Advertise ownership first so Motion can restore its background on its next tick.
        if (elapsed < 100) return;
        auto& runner = st.runner;
        runner.dormantRoom = runner.dormantOwner = 0;
        runner.dormantName.clear();
        const auto& rooms = input.rooms;
        if (rooms.count > 1) {
            const int activeRoom = input.activeScene == input.ownerScene ? 0 : input.activeScene;
            input.backgroundScene = 0;
            if (rooms.count == 2 && !handoff.failure && now >= st.nextRoomProbe) {
                st.nextRoomProbe = now + 500;
                auto name = [&](int id) {
                    void* args[]{&id};
                    return LiveBundleMountRunner::ReadString(il.Invoke(il.mSceneGetName, nullptr, args));
                };
                const auto a = name(rooms.first), b = name(rooms.second);
                if (RoomPair::Variants(a,b)) {
                    const int firstState=RoomActivity(il,rooms.first), secondState=RoomActivity(il,rooms.second);
                    input.backgroundScene = rooms.Select(activeRoom,firstState,secondState);
                    if (mountContext.log && mountContext.log->write) {
                        const auto msg=std::string("[GakuStage] room activity first=")+std::to_string(rooms.first)+
                            " state="+std::to_string(firstState)+" second="+std::to_string(rooms.second)+
                            " state="+std::to_string(secondState)+" selected="+std::to_string(input.backgroundScene);
                        mountContext.log->write(mountContext.log->context,GAKU_LOG_INFO,msg.c_str());
                    }
                    if (input.backgroundScene) {
                        const bool first = input.backgroundScene == rooms.first;
                        runner.dormantRoom = first ? rooms.second : rooms.first;
                        runner.dormantName = first ? b : a;
                        runner.dormantOwner = input.ownerScene;
                    }
                }
            }
        }
        if (const char* reason = handoff.Blocked(input.backgroundScene, rooms.count)) {
            if (elapsed < 5000) return;
            st.photographyBlockReason = reason;
            LiveBundleMountRunner::TraceScenes(il, mountContext.log, input.ownerScene, input.activeScene);
            LiveBundleMountRunner::TracePhotography(il, input.ownerScene, mountContext.log);
            if (mountContext.log && mountContext.log->write) {
                const auto message = std::string("[GakuStage] mount blocked reason=") + reason +
                    " owner=" + std::to_string(input.ownerScene) + " active=" + std::to_string(input.activeScene) +
                    " environments=" + std::to_string(rooms.count) + " background=" + std::to_string(input.backgroundScene) +
                    " actor=" + std::to_string(input.primaryActor != nullptr) +
                    " motionBackground=" + std::to_string(handoff.sample.backgroundScene) +
                    " motionOwner=" + std::to_string(handoff.sample.ownerScene) +
                    " motion=" + (handoff.failure ? handoff.failure : "ready-or-absent");
                mountContext.log->write(mountContext.log->context, GAKU_LOG_WARNING, message.c_str());
            }
            handoffExpired = true;
        }
    }
    st.motionHandoffStarted = 0;
    const bool samePhotographyOwner = input.photography && st.externalOwnerScene &&
        st.externalOwnerScene == input.ownerScene && st.externalOwnerSession == input.session;
    if (st.requirePhotographyInput && samePhotographyOwner && !input.backgroundScene && !venueTransition) {
        if (!st.backgroundMissingSince) st.backgroundMissingSince = now;
        if (now - st.backgroundMissingSince < 400) return;
    }
    st.backgroundMissingSince = 0;
    if (st.requirePhotographyInput || handoffExpired) {
        const bool admitted = input.photography && (input.backgroundScene || venueTransition);
        const bool ownerChanged = st.externalOwnerScene &&
            (st.externalOwnerScene != input.ownerScene || st.externalOwnerSession != input.session || (!venueTransition && st.runner.expectedBackground != input.backgroundScene));
        if (!admitted || ownerChanged || handoffExpired) {
            const bool leavingPhotography = st.externalOwnerScene != 0;
            st.runner.RequestUnmount(leavingPhotography);
            st.roarRunner.RequestUnmount(leavingPhotography);
            st.requirePhotographyInput = false;
            st.useMeniGeometry = false;
            st.meniPlaying = st.roarPlaying = false;
            st.performanceCamera = false;
            st.performanceCast = {};
            st.performancePlacements = {};
            st.sourceKind = GAKU_STAGE_SOURCE_NONE;
            st.mountStatus = leavingPhotography ? GAKU_STAGE_STATUS_LOADING :
                st.outsidePhotography ? GAKU_STAGE_STATUS_IDLE : GAKU_STAGE_STATUS_FAILED;
            st.enabled = false;
            st.activeStageId.clear();
            st.externalProfileId.clear();
            st.show.tracks.reset();
            st.activeAssetKey.clear();
            if (mountContext.log && mountContext.log->write)
                mountContext.log->write(mountContext.log->context, leavingPhotography ? GAKU_LOG_INFO : GAKU_LOG_WARNING,
                    handoffExpired ? "[GakuStage] Photography handoff timed out; mount cancelled." :
                    leavingPhotography ? "[GakuStage] Photography ended; retiring Stage before native scene loading." :
                    "[GakuStage] Internal stage requires an active photography session.");
        } else {
            st.externalOwnerScene = input.ownerScene;
            st.externalOwnerSession = input.session;
            st.runner.expectedBackground = input.backgroundScene;
            if (st.useMeniGeometry) st.meniGeometry.Place(st.meniPlacement);
            st.meniMotion = st.sourceKind==GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE && motion.hasMotion && std::isfinite(motion.sourceSeconds);
            if (st.sourceKind==GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE && st.meniFollow) {
                st.timeSeconds = st.meniMotion ? std::clamp(float(motion.sourceSeconds), 0.f, st.durationSeconds) : 0.f;
                st.meniPlaying = st.meniMotion && motion.playing && st.timeSeconds < st.durationSeconds;
            } else if (st.sourceKind==GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE && st.mountStatus==GAKU_STAGE_STATUS_LOADED && st.meniPlaying && std::isfinite(deltaTime) && deltaTime > 0.0f) {
                st.timeSeconds = std::min(st.timeSeconds + deltaTime, st.durationSeconds);
                if (st.timeSeconds >= st.durationSeconds) st.meniPlaying = false;
            }
            input.sourceSeconds = st.timeSeconds;
        }
    }
    if (!st.useMeniGeometry || !st.runner.pendingBundlePath.empty() || st.runner.wantUnmount)
        st.meniGeometry.Reset(st.il2cpp);
    const auto prepareStage = [](UnityIl2CppBridge& il, int scene, void* context) {
        auto& mount = *static_cast<StageMountContext*>(context);
        if (mount.state.useMeniGeometry && !mount.runtime.Bind(il, scene, mount.input)) return false;
        mount.state.stageLightingReady = mount.state.stageLighting.Bind(il, scene, mount.state.useMeniGeometry, mount.log, PhotographyLighting::Scope::Imported, 0,
            mount.state.sourceKind==GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE || !mount.state.externalProfileId.empty());
        if(mount.state.sourceKind==GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE && mount.input.photography){
            mount.state.show.reflections.Bind(il,scene,mount.state.useMeniGeometry);
            if(mount.log && mount.log->write){
                const auto& materials=mount.state.show.reflections;
                const auto msg="[GakuStage] External materials scene="+std::to_string(scene)+
                    " slots="+std::to_string(materials.targets.size())+" skipped="+std::to_string(materials.skipped)+
                    " floors="+std::to_string(std::count_if(materials.targets.begin(),materials.targets.end(),
                        [](const auto& t){return t.nativeFloor;}))+" lamps="+std::to_string(materials.timeline!=nullptr);
                mount.log->write(mount.log->context,GAKU_LOG_INFO,msg.c_str());
            }
        }
        mount.state.stageLighting.Apply(il, mount.state.preservePhotography);
        auto& state = mount.state;
        if(state.sourceKind==GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE && mount.input.photography){
            state.show.Bind(il,scene,mount.input.ownerScene,mount.input.backgroundScene,state.useMeniGeometry,mount.input.primaryActor);
            state.durationSeconds=std::max(state.durationSeconds,state.show.directorDuration);
            state.show.SetDuration(state.durationSeconds);
            state.meniPlaying=state.autoStartExternal && state.durationSeconds>0 && state.show.issue.empty();
            state.autoStartExternal=false;
        }
        if(!state.externalProfileId.empty() && mount.input.photography){
            state.show.Bind(il,scene,mount.input.ownerScene,mount.input.backgroundScene,false,mount.input.primaryActor);
            state.show.basis=external::Quaternion::FromEulerDegreesXYZ(0,0,0);
        }
        if (state.sourceKind == GAKU_STAGE_SOURCE_NATIVE_LIVE && state.roarBundle.empty() &&
            state.venueProfile.IsObject()) {
            state.roarPerformance.Bind(il, scene, state.venueProfile,
                std::filesystem::path(state.pluginsDir).parent_path().parent_path(), {}, nullptr);
            state.roarPerformance.LoadVenueMarks(state.venueProfile);
            state.venueMarksActive = true;
            state.lightingGroups = NativeStageEquipment::all;
            state.stageEquipment.Bind(il, scene, scene, true, false, false);
        }
        return true;
    };
    stall.Mark("movieAndScene",GetTickCount64());
    auto* log = mountContext.log;
    const bool retiringStage = st.runner.wantUnmount || !st.runner.pendingBundlePath.empty();
    // A cancelled SetupAsync can still own scene components until its
    // continuation completes. Never detach either scene before draining it.
    if (st.liveBinder.Pending() && (retiringStage || st.roarBundle.empty() || st.roarFailed ||
        st.roarRunner.wantUnmount || !input.photography)) {
        if (!st.liveBinder.Retire(st.il2cpp,log)) {
            st.mountStatus=GAKU_STAGE_STATUS_LOADING;
            return;
        }
    }
    if (retiringStage) {
        st.show.Reset(st.il2cpp);
        if (std::exchange(st.venueMarksActive, false)) {
            st.roarPerformance.Reset(st.il2cpp);
            st.stageEquipment.Reset(st.il2cpp);
        }
        // Do not let one asynchronous unload delay returning the other bundle identity.
        st.stageProbes.Clear(st.il2cpp);
        st.stageSky.Clear(st.il2cpp);
        st.roarRunner.DetachForPhotographyExit(st.il2cpp, log);
        st.runner.DetachForPhotographyExit(st.il2cpp, log);
        RestoreOriginalEnvironment(st);
        st.stageLighting.Reset(st.il2cpp);
        st.stageLightingReady = false;
    }
    const bool retiringRoar = st.roarBundle.empty() || retiringStage || st.roarFailed;
    if (retiringRoar) {
        if (st.roarFailed || st.runner.wantUnmount) st.timelineMemory.reset();
        st.monitorStatusFrame = -1;
        st.nextMonitorStatusSample = 0;
        st.pendingGobo02Track.reset();
        st.requestedVocalVersion.reset();
    }
    if (const auto enabled = std::exchange(st.pendingGobo02Track, std::nullopt);
        enabled && input.photography && st.roarRunner.step == LiveBundleMountRunner::Step::Active &&
        !st.roarTimeline.SetGobo02TrackEnabled(st.il2cpp, *enabled) && log && log->write) {
        log->write(log->context, GAKU_LOG_WARNING, "[GakuStage] Could not apply the requested Gobo_02 track state.");
    }
    if (retiringRoar && st.pendingVocal) {
        st.cachedVocal.Cancel();
        st.pendingVocal.reset();
    }
    if (retiringRoar && st.roarRunner.step != LiveBundleMountRunner::Step::Idle) {
        st.loggedBackgroundPlayer = -1;
        st.loggedBackgroundStatus = {};
        st.nextBackgroundLog = 0;
        st.motionActorVisibility = false;
        st.vocalCut.Clear();
        st.examAudio.Retire(st.il2cpp);
        st.roarAudio.Reset();
        st.roarAudioAttempted = false;
        st.cachedAudio.Cancel();
        st.initialAudioDownload = {};
        st.cachedAudioPending = false;
        st.roarPerformance.Reset(st.il2cpp);
        if (st.runner.wantUnmount) { st.requestMotionPose = false; st.ReleaseMotionCamera(); }
        if (!st.liveBinder.Retire(st.il2cpp,log)) return;
        st.roarTimeline.Reset(st.il2cpp);
        st.stageEquipment.Reset(st.il2cpp);
        st.roarLighting.Reset(st.il2cpp);
        st.roarLightingReady = false;
        st.roarRunner.RequestUnmount();
        const int result = st.roarRunner.Tick(st.il2cpp, log);
        if (result != 0 && retiringStage) {
            st.mountStatus = result < 0 ? GAKU_STAGE_STATUS_FAILED : GAKU_STAGE_STATUS_LOADING;
            return;
        }
    }
    st.runner.fallbackOffset = {};
    if (st.runner.step == LiveBundleMountRunner::Step::LoadingScene && input.photography)
        st.runner.expectedBackground = input.backgroundScene;
    if (!st.roarBundle.empty() && !st.roarFailed && input.photography && input.primaryActor &&
        st.runner.step == LiveBundleMountRunner::Step::LoadingScene) {
        auto& il = st.il2cpp;
        auto* actor = il.Invoke(il.mComponentGetGo, input.primaryActor);
        if (actor && il.ReadSceneHandle(actor) == input.ownerScene) {
            auto* gameObject = il.FindClass("UnityEngine", "GameObject");
            auto* transform = il.FindClass("UnityEngine", "Transform");
            if (gameObject && transform) {
                auto* pivot = il.Invoke(il.classGetMethod(gameObject, "get_transform", 0), actor);
                if (pivot) {
                    auto p = il.ReadValue<std::array<float, 3>>(il.classGetMethod(transform, "get_position", 0), pivot);
                    if (std::all_of(p.begin(), p.end(), [](float x) { return std::isfinite(x); }))
                        st.runner.fallbackOffset = p;
                }
            }
        }
    }
    st.runner.photographyOwner = input.photography ? input.ownerScene : 0;
    // Share the room lifecycle without enabling native Live binding for external shows.
    st.runner.externalVenue = st.sourceKind == GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE || !st.externalProfileId.empty();
    st.runner.independentLive = st.sourceKind == GAKU_STAGE_SOURCE_NATIVE_LIVE && st.externalProfileId.empty();
    const auto roarAlignment = st.runner.fallbackOffset;
    int32_t status = st.runner.Tick(st.il2cpp, log, +prepareStage, &mountContext,
        [&](bool start) { return repairMount(st.runner, start); });
    if (st.runner.independentLive) {
        if (status == GAKU_STAGE_STATUS_IDLE && st.roarFailed && !st.requirePhotographyInput)
            status = GAKU_STAGE_STATUS_FAILED;
        if (status == GAKU_STAGE_STATUS_FAILED) {
            if (st.runner.venueFailure) st.performanceError = st.runner.venueFailure;
            else if (!st.performanceError) st.performanceError = "舞台加载失败，请检查场景和资源。";
        }
    }
    st.stageProbes.FinishUnload(st.il2cpp, st.runner);
    for (auto* runner : {&st.runner, &st.roarRunner}) {
        if (runner->bundleUnloadFailures && log && log->write) {
            const auto warning = "[GakuStage] Bundle unload failed count=" +
                std::to_string(std::exchange(runner->bundleUnloadFailures, size_t{}));
            log->write(log->context, GAKU_LOG_WARNING, warning.c_str());
        }
    }
    if (st.exitSweep && il.ReadBool(il.mIsDone, il.gcTarget(st.exitSweep))) {
        st.runner.FreeHandle(il, st.exitSweep);
        if (log && log->write) {
            const auto msg = "[GakuStage] Photography exit sweep complete" + StageGpuUsage();
            log->write(log->context, GAKU_LOG_INFO, msg.c_str());
        }
    }
    // Unload(false) returns bundle identities early. Reclaim unreferenced
    // assets only once both owned scenes have drained, never during a song.
    if (!st.exitSweep && TakePhotographySweep(st.runner, st.roarRunner, input.photography,
                                              st.liveBinder.Pending())) {
        auto* resources = il.FindClass("UnityEngine", "Resources");
        auto* sweep = resources ? il.classGetMethod(resources, "UnloadUnusedAssets", 0) : nullptr;
        auto* operation = sweep ? il.Invoke(sweep, nullptr) : nullptr;
        if (operation) st.exitSweep = il.gcNew(operation, false);
        if (log && log->write) {
            const auto msg = std::string("[GakuStage] Photography exit sweep ") +
                (operation ? "started" : "unavailable") + StageGpuUsage();
            log->write(log->context, operation ? GAKU_LOG_INFO : GAKU_LOG_WARNING, msg.c_str());
        }
    }
    if (status != GAKU_STAGE_STATUS_LOADED) {
        st.show.Reset(st.il2cpp);
        st.stageProbes.Clear(st.il2cpp);
        st.stageSky.Clear(st.il2cpp);
        if (st.originalEnvironmentScene || st.originalPhotographyOwnerScene) RestoreOriginalEnvironment(st);
        st.meniGeometry.Reset(st.il2cpp);
        st.stageLighting.Reset(st.il2cpp);
        st.stageLightingReady = false;
    }
    else if (st.useMeniGeometry && !st.meniGeometry.Tick(st.il2cpp, input)) {
        if (st.hasLogService) st.logService.write(st.logService.context, GAKU_LOG_WARNING,
            "[GakuStage] Meni geometry update failed; restoring photography background.");
        st.meniGeometry.Reset(st.il2cpp);
        st.runner.RequestUnmount();
        st.useMeniGeometry = false;
    }
    if(status==GAKU_STAGE_STATUS_LOADED && st.sourceKind==GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE && !st.runner.wantUnmount){
        const bool freeCamera=st.presetCameraSuspended;
        const auto& light=st.show.lighting;
        const int grade=light.GradeStrength()?light.color:-1;
        st.stageLighting.ApplyGrade(st.il2cpp,grade,light.GradeStrength());
        st.show.reflections.Tick(st.il2cpp,grade,light.GradeStrength());
        st.show.Tick(st.il2cpp,st.timeSeconds,st.meniPlaying,st.meniFollow,st.motionOwnsActorPose,freeCamera,
            st.meniPlacement,st.meniGeometry.Anchor(),st.show.lighting.color,st.show.lighting.GradeStrength(),st.contactShadowsEnabled,st.shadowSize);
        if(!st.show.issue.empty()) st.meniPlaying=false;
        st.movie.Observe(st.timeSeconds,st.meniPlaying);
        if(st.useMeniGeometry) st.stageLighting.OverlayVisible(st.il2cpp,st.show.ground);
    }
    if(status==GAKU_STAGE_STATUS_LOADED && !st.runner.wantUnmount && !st.externalProfileId.empty()){
        const auto& light=st.show.lighting;
        st.stageLighting.ApplyGrade(st.il2cpp,light.GradeStrength()?light.color:-1,light.GradeStrength());
    }
    if (status == GAKU_STAGE_STATUS_LOADED && st.useMeniGeometry && st.meniGeometry.Bound()) {
        const float f = st.timeSeconds * 30.f;
        const bool crossing = (f >= 1775 && f < 1830) || (f >= 1960 && f < 2055) || (f >= 2330 && f < 2445);
        const bool grade = st.show.lighting.GradeStrength()>0 && st.stageLighting.GradeCount();
        st.meniGeometry.Effects(st.il2cpp, grade, (st.show.view.camera || (st.meniFollow && st.meniMotion && motion.trackCamera)) && crossing);
    }
    if (status == GAKU_STAGE_STATUS_LOADED && st.stageLightingReady)
        st.stageLighting.Apply(st.il2cpp, st.preservePhotography);
    if (status == GAKU_STAGE_STATUS_LOADED && !st.runner.wantUnmount) {
        const auto candidateBackground = st.runner.venue.OwnsTransition() ? 0 : st.runner.hiddenBackgroundScene ?
            st.runner.hiddenBackgroundScene : input.backgroundScene;
        const auto background = candidateBackground != st.runner.mountedSceneHandle &&
            candidateBackground != st.roarRunner.mountedSceneHandle ? candidateBackground : 0;
        const auto owner = input.photography ? input.ownerScene : 0;
        if (owner && (st.originalEnvironmentScene != background || st.originalPhotographyOwnerScene != owner)) {
            RestoreOriginalEnvironment(st);
            st.originalEnvironmentScene = background;
            st.originalPhotographyOwnerScene = owner;
            st.originalEnvironmentLightingReady =
                st.originalEnvironmentLighting.Bind(st.il2cpp, owner, false, log,
                    PhotographyLighting::Scope::OriginalEnvironment, background) &&
                st.originalEnvironmentLighting.HasTargets();
            st.originalActorLighting.Bind(st.il2cpp, owner, false, log,
                PhotographyLighting::Scope::OriginalActors, background);
            st.originalBackgroundCollidersReady = st.originalBackgroundColliders.BindBackgroundColliders(st.il2cpp, background);
            if(st.sourceKind==GAKU_STAGE_SOURCE_NATIVE_LIVE && !st.roarBundle.empty())
                st.liveShadows.Bind(st.il2cpp,owner,background);
        }
        const bool isolateLive=owner && st.sourceKind==GAKU_STAGE_SOURCE_NATIVE_LIVE &&
            !st.preservePhotography && !st.roarFailed && !st.motionOwnsActorPose &&
            st.roarPerformance.ActorsActive() && !st.roarBundle.empty();
        if(isolateLive){
            if(!st.liveBackground.Active())
                st.liveBackground.BeginLive(st.il2cpp,owner,background,st.runner.mountedSceneHandle);
            else st.liveBackground.Tick(st.il2cpp);
        } else st.liveBackground.End(st.il2cpp);
        st.liveShadows.Apply(st.il2cpp,isolateLive);
        const bool isolatePhysics=st.show.forces.Active() || st.liveBackground.Active();
        if (st.originalBackgroundCollidersReady)
            st.originalBackgroundColliders.Apply(st.il2cpp, st.suppressOriginalColliders || isolatePhysics, isolatePhysics);
        if (st.originalEnvironmentLightingReady)
            st.originalEnvironmentLighting.Apply(st.il2cpp, true, true);
        if (st.originalActorLighting.HasTargets())
            st.originalActorLighting.Apply(st.il2cpp, true, true);
    }
    const double standaloneActorDuration = st.performanceProfile.FloatPath("hifActorDuration", 0.f);
    const bool standaloneActorStage = standaloneActorDuration > 0;
    const bool standaloneVenueEffects = st.performanceProfile.BoolPath("venueEffects", false);
    if (status == GAKU_STAGE_STATUS_LOADED && st.venueMarksActive && st.roarBundle.empty()) {
        st.roarPerformance.TickVenueMarks(st.il2cpp, input, st.performanceCast, {});
        st.stageEquipment.Apply(st.il2cpp, st.preservePhotography ? 0 : st.lightingGroups, true);

    }
    if (status == GAKU_STAGE_STATUS_LOADED && !st.roarBundle.empty() && !st.roarFailed) {
        st.roarRunner.replaceBackground = false;
        if (st.roarRunner.step == LiveBundleMountRunner::Step::Idle) {
            st.roarOffset = st.runner.usedFallbackOffset ? roarAlignment : std::array<float, 3>{};
            const auto timelinePath = std::filesystem::path(
                std::u8string(st.roarBundle.begin(), st.roarBundle.end()));
            st.roarRunner.RequestMount(st.roarBundle,
                timelinePath.parent_path() == std::filesystem::path(st.assetsDir) ||
                timelinePath.parent_path() == std::filesystem::path(st.pluginsDir) / L"GakuStage.Assets",
                st.timelineMemory && !st.timelineMemory->original.timeline.path.empty()
                    ? st.timelineMemory : std::move(st.timelineMemory));
        }
        const unsigned tracks = st.roarTracks & ~(st.preservePhotography ? kPhotographySuppressedTracks : 0u);
        struct RoarMountContext {
            StageRuntimeState& state;
            GakuLogService* log;
            unsigned tracks;
            bool cameraBound{};
        } context{st, log, tracks};
        const auto prepareOriginal = [](UnityIl2CppBridge& il, int scene, void* raw) {
            auto& mount = *static_cast<RoarMountContext*>(raw);
            auto& state = mount.state;
            if (!state.performanceProfile.BoolPath("nativeVocalSources",false) ||
                !state.externalProfileId.empty()) return true;
            return state.roarTimeline.PrepareOriginal(il,scene,state.performanceProfile,mount.log,state.roarRunner.AssetLookupDependencies());
        };
        const auto bindRoar = [](UnityIl2CppBridge& il, int scene, void* raw) {
            auto& mount = *static_cast<RoarMountContext*>(raw);
            auto& state = mount.state;
            if (state.performanceProfile.BoolPath("nativeVocalSources",false) && state.externalProfileId.empty() &&
                !state.roarTimeline.PrepareOriginal(il,scene,state.performanceProfile,mount.log,state.roarRunner.AssetLookupDependencies())) return false;
            const auto layout = state.performanceProfile.StringPath("environmentPrefab", "");
            if (!layout.empty() && state.ExamActorTrack() && state.externalProfileId.empty()) {
                const bool attached = AttachEnvironmentPrefab(il, scene, state.roarRunner.AssetLookupDependencies(), layout);
                if (mount.log && mount.log->write)
                    mount.log->write(mount.log->context, attached ? GAKU_LOG_INFO : GAKU_LOG_WARNING,
                        (std::string("[GakuStage] Exam layout ") + layout + (attached ? " attached" : " failed")).c_str());
                if (!attached) return false;
            }
            state.roarLightingReady = state.roarLighting.Bind(il, scene, false, mount.log);
            state.roarLighting.Apply(il, state.preservePhotography);
            if (state.roarOffset != std::array<float, 3>{} &&
                !LiveBundleMountRunner::TranslateSceneRoots(il, scene, state.roarOffset)) return false;
            state.lightingGroups = NativeStageEquipment::all;
            const bool muteGobo02OnMount = state.activeStageId == "env_3d_live_hski004-00-noon";
            const bool muteCampusCartLight = state.activeStageId == "env_3d_live_all002-00-noon" &&
                state.performanceProfile.StringPath("timeline", "") == "tln_live_all-002-stage-performance.bundle";
            state.stageEquipment.Bind(il, scene, state.runner.mountedSceneHandle,
                state.performanceProfile.BoolPath("nativeVolumeFog", false),
                muteGobo02OnMount, muteCampusCartLight);
            const bool hasStageTracks = state.roarTimeline.Bind(il, scene, mount.tracks,
                state.stageEquipment.ReceiverBound(),
                state.activeStageId == "env_3d_live_hifstage-00-00-noon" || state.performanceProfile.BoolPath("nativeLightingMaster", false),
                muteGobo02OnMount, state.runner.independentLive &&
                    (!state.ExamActorTrack() || state.performanceProfile.BoolPath("nativeLightingMaster",false)));
            if (state.performanceProfile.IsObject()) {
                const auto dependencies = state.roarRunner.AssetLookupDependencies();
                state.roarPerformance.Bind(il, scene, state.performanceProfile,
                    std::filesystem::path(state.pluginsDir).parent_path().parent_path(),
                    dependencies, &state.performanceError,
                    // Exam Actor tracks are created after scene setup. Their targets and marks
                    // belong to the photography player, not the authored Live cast/layout.
                    state.runner.independentLive && !state.ExamActorTrack() ? &state.liveBinder : nullptr);
                state.roarPerformance.WarmLive(il,scene,state.performanceProfile,mount.log);
                state.roarPerformance.SetActorReturnLog(mount.log);
                state.roarPerformance.BeginPlacementLog(state.activeStageId);
                state.roarPerformance.ConnectPoseUpdates(il,state.host);
                if (state.roarPerformance.EngineLive() && mount.log && mount.log->write)
                    mount.log->write(mount.log->context, GAKU_LOG_INFO,
                        "[GakuStage] Live transport: native Actor director, Unity animation, Swing and wind.");
                if (state.performanceError && mount.log && mount.log->write)
                    mount.log->write(mount.log->context, GAKU_LOG_WARNING, state.performanceError);
                if (!state.roarPerformance.HifActorReady() && state.venueProfile.IsObject() &&
                    state.performanceProfile.BoolPath("venueEffects", false)) {
                    state.roarPerformance.LoadVenueMarks(state.venueProfile);
                    state.venueMarksActive = true;
                }
                state.roarPerformance.BindVirtualActorShader(il, dependencies);
                state.performanceCamera = state.roarPerformance.CameraReady();
                mount.cameraBound = state.performanceCamera;
                if (state.sourceKind == GAKU_STAGE_SOURCE_NATIVE_LIVE) {
                    state.requestMotionCamera = state.performanceCamera;
                    state.requestMotionPose = state.roarPerformance.ActorReady();
                    state.ClaimMotion();
                }
                state.actorPropsEnabled = state.actorSweatEnabled = allActorSlotsEnabled;
                state.subtitlesEnabled = true;
                state.subtitleOverlayEnabled = state.keepSubtitleOverlay;
                state.roarPerformance.BindActorProps(il, state.performanceProfile, dependencies);
                state.roarPerformance.BindActorRigMotions(il, state.performanceProfile, dependencies);
                if (mount.log && mount.log->write) {
                    const auto info = std::string("[GakuStage] masterTracks=")+std::to_string(state.roarTimeline.MasterTracks())+
                        " masterAudience="+std::to_string(state.roarTimeline.MasterAudience())+" Performance preset bindings for " +
                        state.activeStageId + ": actor=" +
                        (state.roarPerformance.ActorReady() ? "1" : "0") + " camera=" +
                        (state.roarPerformance.CameraReady() ? "1" : "0") + " equipmentReceiver=" +
                        (state.stageEquipment.ReceiverBound() ? "1" : "0") + " equipmentValues=" +
                        std::to_string(state.stageEquipment.BindingCount()) + " actorProps=" +
                        std::to_string(state.roarPerformance.ActorPropsReady());
                    mount.log->write(mount.log->context, GAKU_LOG_INFO, info.c_str());
                }
            }
            if (state.runner.independentLive && state.runner.venue.OwnsTransition()) {
                auto declared = [&](const char* name) {
                    const auto* value = state.performanceProfile.Find(name);
                    return value && value->IsArray() && value->Size() != 0;
                };
                const bool bound = state.runner.venue.BindPerformance(state.runner.photographyOwner,
                    state.runner.mountedSceneHandle, scene, {hasStageTracks, state.roarPerformance.ActorReady(),
                    state.roarPerformance.CameraReady(), declared("actorTracks"), declared("cameraShots") || state.performanceProfile.IntPath("endingCameraCount",0)>0});
                if (mount.log && mount.log->write)
                    mount.log->write(mount.log->context, bound ? GAKU_LOG_INFO : GAKU_LOG_WARNING,
                        bound ? "[GakuStage] Independent Live bindings ready." :
                                "[GakuStage] Independent Live bindings incomplete.");
                return bound;
            }
            return hasStageTracks || state.roarPerformance.ActorReady() || state.roarPerformance.CameraReady();
        };
        // Actor-only exam scenes have no authored master or Live environment to set up.
        const bool nativeSetup=st.runner.independentLive &&
            !(standaloneActorStage && !st.performanceProfile.BoolPath("nativeLightingMaster",false));
        stall.Mark("scene",GetTickCount64());
        status = st.roarRunner.Tick(st.il2cpp, log, nativeSetup ? +prepareOriginal : +bindRoar, &context,
            [&](bool start) { return repairMount(st.roarRunner, start); });
        if (nativeSetup && status == GAKU_STAGE_STATUS_LOADED) {
            const int timelineScene=st.roarRunner.mountedSceneHandle;
            status=st.liveBinder.Tick(st.il2cpp, input.photography ? input.ownerScene : 0,
                st.runner.mountedSceneHandle, timelineScene, st.timeSeconds, log,
                [&]{return bindRoar(st.il2cpp,timelineScene,&context);},
                (st.activeStageId=="env_3d_lesson_danceroom-00-00-noon" &&
                 st.performanceAudioVersion.starts_with("ending-004-")) ||
                (standaloneActorStage && st.activeStageId.starts_with("env_3d_prod_")),
                standaloneActorStage);
        }
        if (status == GAKU_STAGE_STATUS_LOADED && !st.roarEndHeld) {
            st.runner.ResumeEndParticles(st.il2cpp);
            st.roarRunner.ResumeEndParticles(st.il2cpp);
            st.durationSeconds = st.performanceDuration > 0.f ? st.performanceDuration : static_cast<float>(st.roarTimeline.Duration());
            const bool venueAudio = standaloneVenueEffects && st.performanceProfile.BoolPath("venueAudio", false);
            if (standaloneActorStage) {
                st.examAudio.Request(st.il2cpp,st.examMusic,log);
                if (st.examAudio.Poll(st.il2cpp,log)) st.ResetMusicClock();
                if (st.examMusic.empty()) st.ResetMusicClock();
                if (st.examAudio.Failed() && st.examAudio.Ready())
                    st.examMusic=st.examAudio.Active();
            }
            if (!standaloneActorStage && (!standaloneVenueEffects || venueAudio) && !st.roarAudioAttempted) {
                st.roarAudioAttempted = true;
                const bool native = st.externalProfileId.empty() && NativeStageAudio::Open(st.il2cpp, st.pluginsDir, st.activeAssetKey,
                    st.performanceAudioVersion, st.roarAudio, log);
                st.roarSeekPending |= native;
                if (!native && st.externalProfileId.empty()) st.initialAudioDownload = NativeStageAudio::Download(
                    st.il2cpp, st.pluginsDir, st.activeAssetKey, st.performanceAudioVersion);
                st.cachedAudioPending = st.externalProfileId.empty() && !native && !st.initialAudioDownload && st.cachedAudio.Start(
                    st.pluginsDir, st.activeAssetKey, st.durationSeconds, st.performanceAudioVersion);
                if (!native && !st.initialAudioDownload && !st.cachedAudioPending) {
                    const auto& wav = st.performanceAudio;
                    if (!wav.empty() &&
                        !st.roarAudio.Open(std::filesystem::path(std::u8string(wav.begin(), wav.end()))) &&
                        log && log->write)
                        log->write(log->context, GAKU_LOG_WARNING, "[GakuStage] Performance WAV unavailable.");
                }
            }
            if (const auto outcome = NativeOctoDownload::Poll(st.il2cpp, st.initialAudioDownload);
                st.initialAudioDownload && outcome) {
                const bool downloaded = *outcome;
                st.initialAudioDownload = {};
                if (downloaded && NativeStageAudio::Open(st.il2cpp, st.pluginsDir, st.activeAssetKey,
                        st.performanceAudioVersion, st.roarAudio, log)) {
                    st.roarSeekPending = true;
                } else {
                    st.cachedAudioPending = st.cachedAudio.Start(
                        st.pluginsDir, st.activeAssetKey, st.durationSeconds, st.performanceAudioVersion);
                    if (!st.cachedAudioPending && !st.performanceAudio.empty()) {
                        const auto& wav = st.performanceAudio;
                        st.roarAudio.Open(std::filesystem::path(std::u8string(wav.begin(), wav.end())));
                        st.roarSeekPending |= st.roarAudio.Ready();
                    }
                    if (log && log->write) log->write(log->context, GAKU_LOG_WARNING,
                        "[GakuStage] Native performance audio download or load failed.");
                }
            }
            if (st.cachedAudioPending) {
                const auto result = st.cachedAudio.Poll(st.roarAudio);
                st.cachedAudioPending = result == CachedStageAudio::Result::Pending;
                if (result == CachedStageAudio::Result::Ready) {
                    st.roarSeekPending = true;
                    if (log && log->write)
                        log->write(log->context, GAKU_LOG_INFO, "[GakuStage] Performance audio decoded from Octo into memory.");
                } else if (result == CachedStageAudio::Result::Failed) {
                    const auto& wav = st.performanceAudio;
                    if (!wav.empty())
                        st.roarAudio.Open(std::filesystem::path(std::u8string(wav.begin(), wav.end())));
                    st.roarSeekPending = true;
                    if (log && log->write)
                        log->write(log->context, GAKU_LOG_WARNING, "[GakuStage] Octo audio decode failed; tried the performance WAV.");
                }
            }
            // Unity audio and Octo operations must stay on the game thread.
            if (st.requestedVocalVersion && !st.vocalCut.Active()) {
                const auto version = std::exchange(st.requestedVocalVersion, std::nullopt);
                if (st.performanceError == kVocalSwitchError) st.performanceError = "";
                if (!SwitchStageVocal(st, *version)) {
                    st.cachedVocal.Cancel();
                    st.pendingVocal.reset();
                    st.performanceError = kVocalSwitchError;
                }
            }
            PollStageVocal(st, log);
            const bool movieTrackEnabled =
                (st.roarTimeline.AvailableTracks() & tracks & RoarTimeline::presentationTrack) != 0;
            const auto backgroundPreparation = movieTrackEnabled
                ? st.roarPerformance.PrepareBackgroundMovies(st.il2cpp)
                : NativeBackgroundMovies::Preparation::Ready;
            const bool backgroundReady = !st.cachedAudioPending &&
                backgroundPreparation != NativeBackgroundMovies::Preparation::Pending;
            if (backgroundPreparation == NativeBackgroundMovies::Preparation::Failed && st.roarPlaying) {
                if (st.performanceError != "原生影片首帧准备失败，已自动放行演出继续播放。") {
                    st.performanceError = "原生影片首帧准备失败，已自动放行演出继续播放。";
                    if (log && log->write) log->write(log->context, GAKU_LOG_WARNING, st.performanceError);
                }
            }
            using Phase=LivePrerender::Phase;
            auto& pre=st.prerender;
            if (pre.phase==Phase::Off && st.runner.independentLive && !standaloneActorStage &&
                !standaloneVenueEffects && st.roarPerformance.EngineLive() && st.performanceCamera &&
                !st.roarPlaying && !st.roarEndHeld && st.timeSeconds==0 && !st.movie.Busy() && !st.motionCapture.Offline() &&
                !st.prerenderDone) {
                pre.Begin(now);
                st.prerenderDone=true;
            }
            // A native mount owns its authored camera through prerender only.
            // After Ready the user may take free control again, even at t=0.
            if (nativeSetup && input.photography && st.performanceCamera &&
                (context.cameraBound || pre.Pending()) && st.presetCameraSuspended) {
                free.ReturnToPreset(owner,now);
                st.presetCameraSuspended=free.SuspendsPreset();
                if(!st.presetCameraSuspended){
                    st.requestMotionCamera=true;
                    if(log && log->write)log->write(log->context,GAKU_LOG_INFO,
                        "[GakuStage] Live mount: free camera released for preset output");
                }
            }
            const auto prior=pre.phase;
            const auto priorFilm=pre.film;
            const auto& previewMovies=st.roarPerformance.BackgroundMovies();
            if (pre.Pending()) {
                const bool ready=backgroundReady && !st.initialAudioDownload;
                const bool cameraReady=st.WantsPresetCamera() && st.roarPerformance.StageCameraOutput() &&
                    st.roarPerformance.CameraActive();
                const bool film=prior==Phase::Film;
                const int player=film?int(pre.film):previewMovies.Selected();
                const bool needsMovie=film || (prior==Phase::Rewind && player>=0);
                pre.ObserveOutput(st.roarPerformance.StageRenderFrames(),st.roarPerformance.CameraRenderWrites(),
                    cameraReady && (!needsMovie || previewMovies.Submitted(st.il2cpp,player)));
                const auto completed=pre.draws;
                const bool aligned=prior==Phase::Rewind && pre.draws>=2 &&
                    st.roarTimeline.AtStageStart(st.il2cpp,0.) && st.roarPerformance.AtStageStart(st.il2cpp,0.,0.);
                pre.Step(now,ready,cameraReady,aligned,
                    !st.performanceCamera || backgroundPreparation==NativeBackgroundMovies::Preparation::Failed,
                    movieTrackEnabled && previewMovies.Enabled()?unsigned(previewMovies.Players().size()):0);
                if (prior!=pre.phase || priorFilm!=pre.film) {
                    if(pre.phase==Phase::Rewind || pre.phase==Phase::Failed) {
                        st.timeSeconds=0;
                        st.roarSeekPending=st.roarActorSeekPending=true;
                    }
                    if(pre.phase==Phase::Failed) st.performanceError="原生预渲染未完成，请重新接入舞台。";
                    if(log && log->write) {
                        const auto msg=std::string("[GakuStage] prerender ")+
                            (pre.phase==Phase::Warm?"warm":pre.phase==Phase::Film?"film":pre.phase==Phase::Rewind?"rewind":pre.phase==Phase::Ready?"ready":"failed")+
                            " stage="+st.activeStageId+" render="+std::to_string(st.roarPerformance.StageRenderFrames())+
                            " master="+std::to_string(st.roarTimeline.MasterTime(st.il2cpp))+
                            " resources="+std::to_string(ready)+" camera="+std::to_string(cameraReady)+
                            " aligned="+std::to_string(aligned)+" draws="+std::to_string(completed)+
                            " writes="+std::to_string(pre.lastWrites)+" film="+std::to_string(pre.film)+
                            " selected="+std::to_string(previewMovies.Selected())+" movie="+previewMovies.Status()+
                            " expected="+std::to_string(previewMovies.ExpectedFrame())+
                            " materials="+std::to_string(previewMovies.SubmittedMaterials(st.il2cpp));
                        log->write(log->context,GAKU_LOG_INFO,msg.c_str());
                    }
                }
            }
            stall.Mark("bindingAndWarmup",GetTickCount64());
            using StartAction=StageStartGate::Action;
            if (!st.runner.independentLive || standaloneActorStage) st.startGate={};
            double actorTime = st.performanceDuration > 0
                ? std::min(st.timeSeconds, st.performanceDuration - 0.0001f) : st.timeSeconds;
            const bool checking=st.startGate.prepared && st.roarPlaying && backgroundReady;
            const bool stageReady=!checking || st.roarTimeline.AtStageStart(st.il2cpp,st.timeSeconds);
            const bool castReady=!checking || st.roarPerformance.AtStageStart(st.il2cpp,actorTime,st.timeSeconds);
            const auto renderCount=st.roarPerformance.StageRenderFrames();
            const bool requireRender=st.roarPerformance.CameraActive() &&
                st.roarPerformance.CanCountStageRenderFrames() && st.WantsPresetCamera();
            const auto startAction=st.startGate.Step(st.roarPlaying,
                backgroundReady && status==GAKU_STAGE_STATUS_LOADED,st.timeSeconds,renderCount,
                requireRender,stageReady && castReady,now);
            const bool prepare=startAction==StartAction::Prepare;
            const bool release=startAction==StartAction::Release || std::exchange(st.preparedPlay,false);
            // The recording tick consumes the preceding texture. Emit the parked
            // in-point before allowing Unity to advance the native graphs.
            // A full encoder queue parks the same pose as the offline in-point.
            // Resume only once, after the held texture has actually been submitted.
            const bool holdingFrame=st.exportingOffline && st.movie.HoldingOfflineFrame();
            const bool firstCapture=(release && st.exportingOffline) || settleVideo || holdingFrame;
            const bool resumeCapture=std::exchange(st.resumeAfterCapture,firstCapture) &&
                st.exportingOffline && st.roarPlaying && !release && !holdingFrame;
            const float parkedTime=st.timeSeconds;
            st.checkResumedPose=resumeCapture;
            EngineLiveTransport::ReleaseScope releaseScope(release || resumeCapture,
                movieTrackEnabled && previewMovies.Enabled());
            if (startAction==StartAction::Failed) {
                st.roarPlaying=false;
                st.performanceError="原生演出未在入点就绪，已暂停。";
                if(st.exportingOffline) st.movie.FailOffline(st.performanceError);
                else if (st.movie.Busy()) st.movie.Interrupt(true);
            }
            if ((prepare || release || startAction==StartAction::Failed) && log && log->write) {
                const auto msg=std::string("[GakuStage] stage-start ")+(prepare?"prepare":release?"release":"timeout")+
                    " stage="+st.activeStageId+" target="+std::to_string(st.timeSeconds)+
                    " render="+std::to_string(renderCount)+" master="+std::to_string(st.roarTimeline.MasterTime(st.il2cpp))+
                    " stageReady="+std::to_string(stageReady)+" castReady="+std::to_string(castReady);
                log->write(log->context,GAKU_LOG_INFO,msg.c_str());
            }
            if (prepare) { st.roarSeekPending=true; st.roarActorSeekPending=true; }
            bool seeking = backgroundReady && std::exchange(st.roarSeekPending, false);
            if (!seeking && !release && !st.startGate.pending && st.roarPlaying && backgroundReady) {
                if(st.exportingOffline)st.timeSeconds=st.movie.OfflineTime();
                else if (st.roarAudio.Ready() && st.roarAudio.HasBuffer())
                    st.timeSeconds = std::max(st.timeSeconds, static_cast<float>(st.roarAudio.Position()));
                else {
                    if (std::isfinite(deltaTime) && deltaTime > 0) st.timeSeconds += deltaTime;
                    if(st.roarAudio.Native() && st.roarAudio.Running()){
                        const auto sample=st.roarAudio.Position();
                        const double predicted=st.timeSeconds;
                        const auto target=CatchUpLiveVisual(predicted,sample,st.durationSeconds);
                        if(target>predicted){
                            st.timeSeconds=static_cast<float>(target);
                            if(log && log->write){
                                const auto msg="[GakuStage] visual catch-up stage="+st.activeStageId+
                                    " predicted="+std::to_string(predicted)+" audio="+std::to_string(sample)+
                                    " frameDelta="+std::to_string(deltaTime)+
                                    " master="+std::to_string(st.roarTimeline.MasterTime(st.il2cpp))+
                                    " advanceMs="+std::to_string((target-predicted)*1000.)+
                                    " free="+std::to_string(st.presetCameraSuspended);
                                log->write(log->context,GAKU_LOG_INFO,msg.c_str());
                            }
                        }
                    }
                }
            }
            const bool holdFinalFrame = backgroundReady && st.durationSeconds > 0 &&
                HoldLiveEnding(st) && !st.PlaybackLoop() && st.timeSeconds >= LastLiveFrame(st.durationSeconds);
            const bool recordingEnd = holdFinalFrame || (backgroundReady && st.durationSeconds>0 && st.timeSeconds>=st.durationSeconds);
            // A visual loop (or a visual-only seek) never rewinds the exam soundtrack.
            const bool examAudio=standaloneActorStage && st.examAudio.Ready() && !st.exportingOffline;
            const bool repeatVisual=examAudio || st.PlaybackLoop();
            if (holdFinalFrame) {
                st.timeSeconds = LastLiveFrame(st.durationSeconds);
                st.roarPlaying = false;
                seeking = true;
                st.roarActorSeekPending = true;
            } else if (backgroundReady && st.timeSeconds >= st.durationSeconds) {
                st.timeSeconds = repeatVisual && st.roarPlaying ? 0.f : st.durationSeconds;
                st.roarPlaying = repeatVisual && st.roarPlaying;
                seeking |= st.roarPlaying;
                st.roarActorSeekPending |= st.roarPlaying;
            }
            const bool liveRunning=st.roarPlaying && !st.startGate.pending;
            // Warm only visual graphs. Audio, capture and public transport remain paused.
            const bool visualRunning=(liveRunning && !firstCapture) || pre.phase==Phase::Warm;
            if (!TickVocalCut(st, backgroundReady && status == GAKU_STAGE_STATUS_LOADED, seeking))
                st.performanceError=kVocalSwitchError;
            // Probe each CRI source at its first clip, without seeking the song or recorder.
            const bool filmPreview=pre.phase==Phase::Film;
            const double visualTime=filmPreview?previewMovies.PreviewTime(pre.film):
                settleVideo?st.captureStamp:resumeCapture?parkedTime:st.timeSeconds;
            const bool visualSeek=seeking || (filmPreview && (prior!=pre.phase || priorFilm!=pre.film));
            const bool sampleWind=st.roarPerformance.EnableWind(backgroundReady && movieTrackEnabled);
            if(sampleWind) st.roarPerformance.ReleaseFocusBeforeTimeline(st.il2cpp);
            if(sampleWind &&
               !st.roarTimeline.SampleWindTrack(st.il2cpp,visualTime,tracks,visualRunning,visualSeek))
                st.roarPerformance.EnableWind(false);
            const double hifDuration = standaloneActorDuration;
            actorTime = st.performanceDuration > 0
                ? std::min(st.timeSeconds, st.performanceDuration - 0.0001f) : st.timeSeconds;
            if(filmPreview || resumeCapture || settleVideo) actorTime=visualTime;
            bool actorPaused = !visualRunning;
            bool actorSeek = std::exchange(st.roarActorSeekPending, false) || (filmPreview && visualSeek);
            bool motionReady = true;
            if (standaloneActorStage && st.roarPerformance.HifActorReady()) {
                auto& clock = st.hifActor;
                motionReady = st.roarPerformance.SelectHifMotion(st.il2cpp, clock.motion);
                if (motionReady && clock.autoCastPending && !st.performanceCast[0] &&
                    !st.motionOwnsActorPose && input.photography && st.roarPerformance.ActorSlotReady(0)) {
                    auto& performance = st.roarPerformance;
                    performance.RefreshActors(st.il2cpp, input);
                    const int actor = clock.ChooseOnce(performance.Actors(),
                        [&](const auto& a) {
                            return a.player && st.il2cpp.gcTarget(a.player) && performance.ActorRigAvailable(0,a.id);
                        },
                        [&](const auto& a) {
                            return input.primaryActor && a.controller && st.il2cpp.gcTarget(a.controller)==input.primaryActor;
                        });
                    if (actor) {
                        st.performanceCast[0] = actor;
                        st.requestMotionPose = true;
                        clock.changed = true;
                        if (log && log->write) {
                            const auto msg = "[GakuStage] exam auto cast stage="+st.activeStageId+
                                " slot=0 actor="+std::to_string(actor)+" route=photography-player";
                            log->write(log->context,GAKU_LOG_INFO,msg.c_str());
                        }
                    }
                }
                if (clock.mark != clock.appliedMark) {
                    st.roarPerformance.SelectHifMark(st.performanceProfile.Find("hifActorMarks"), clock.mark);
                    clock.appliedMark = clock.mark;
                }
                const bool changed = std::exchange(clock.changed, false);
                actorPaused = !(clock.follow ? liveRunning : clock.playing);
                const bool hasActor = st.performanceCast[0] != 0;
                if (!clock.follow && clock.playing && hasActor && !changed && std::isfinite(deltaTime) && deltaTime > 0)
                    clock.time = std::fmod(clock.time + deltaTime, hifDuration);
                actorTime = clock.follow
                    ? std::fmod(std::max(0.0, st.timeSeconds + clock.offset), hifDuration)
                    : clock.time;
                actorSeek = changed || (clock.follow && actorSeek) || actorTime < clock.sampled;
                clock.sampled = actorTime;
                actorTime = std::min(actorTime, hifDuration - 0.0001);
            }
            if (st.roarPerformance.ActorReady()) {
                bool initialLiveCast=false;
                if(st.liveCast.pending && st.roarPerformance.EngineLive() && !st.motionOwnsActorPose && input.photography){
                    auto& performance=st.roarPerformance;
                    performance.RefreshActors(st.il2cpp,input);
                    initialLiveCast=st.liveCast.Select(st.performanceCast,performance.Actors(),
                        [&](size_t i){return performance.ActorSlotReady(i);},
                        [&](size_t i,const auto& actor){
                            return actor.controller && st.il2cpp.gcTarget(actor.controller) &&
                                   performance.ActorRigAvailable(i,actor.id);
                        });
                    if(initialLiveCast) actorSeek=true;
                }
                if(st.externalAutoCast && !st.externalProfileId.empty() && !st.motionOwnsActorPose) {
                    st.roarPerformance.RefreshActors(st.il2cpp,input);
                    for(size_t i=0;i<st.performanceCast.size();++i) if(st.roarPerformance.ActorSlotReady(i)){
                        for(const auto& actor:st.roarPerformance.Actors()){
                            if(!st.roarPerformance.ActorRigAvailable(i,actor.id) ||
                               std::find(st.performanceCast.begin(),st.performanceCast.end(),actor.id)!=st.performanceCast.end()) continue;
                            st.performanceCast[i]=actor.id;
                            break;
                        }
                    }
                    if(!st.roarPerformance.Actors().empty()) st.externalAutoCast=false;
                }
                if (!st.motionOwnsActorPose && input.photography &&
                    st.roarPerformance.DropRemovedActors(st.il2cpp,st.performanceCast)) actorSeek=true;
                stall.Mark("timelineAndAudio",GetTickCount64());
                const auto cast = st.motionOwnsActorPose ? decltype(st.performanceCast){} : st.performanceCast;
                if (st.motionOwnsActorPose) {
                    st.roarPerformance.TickActors(st.il2cpp, input, cast, actorTime,
                        true, actorSeek, actorPaused, st.freezePausedHead, st.performanceStagePupils,
                        st.performancePlacements, st.roarOffset);
                } else if (!motionReady || !st.roarPerformance.TickActors(st.il2cpp, input, cast,
                        actorTime, false, actorSeek, actorPaused, st.freezePausedHead,
                        st.performanceStagePupils,
                        st.performancePlacements, st.roarOffset,
                        actorSeek && sampleWind ? st.roarTimeline.WindPresentation(st.il2cpp) : nullptr)) {
                    if (standaloneActorStage && log && log->write) {
                        const auto msg = "[GakuStage][PhotoCast] phase=rollback stage=" + st.activeStageId +
                            " actor=" + std::to_string(cast[0]) + " time=" + std::to_string(actorTime) +
                            " motionReady=" + std::to_string(motionReady) +
                            " lastSwingStatus=" + st.roarPerformance.SwingOriginStatus();
                        log->write(log->context,GAKU_LOG_WARNING,msg.c_str());
                    }
                    st.performanceCast = {};
                    st.hifActor.playing = false;
                    const bool retry = initialLiveCast ? st.liveCast.Retry() :
                        standaloneActorStage && motionReady && st.hifActor.Retry(cast[0]);
                    if (retry) {
                        if (log && log->write) log->write(log->context,GAKU_LOG_INFO,
                            initialLiveCast ? "[GakuStage] Live initial cast evaluation failed, retrying" :
                            "[GakuStage] exam auto cast not evaluated, waiting for stable player before retry");
                    } else {
                    st.performanceError = !standaloneActorStage ? "预设动作绑定或原生求值失败，已交还角色。" :
                        !motionReady ? "考试动作轨选择失败，已交还角色。" : "考试角色绑定或求值失败，已交还角色。";
                    if (log && log->write) log->write(log->context, GAKU_LOG_WARNING, st.performanceError);
                    }
                } else if(initialLiveCast) {
                    st.liveCast.pending=false;
                    if(st.autoVocalActor && st.automaticVocal) st.pendingVocalActor=cast[0];
                    if(log && log->write){
                        const auto msg="[GakuStage] Live initial cast stage="+st.activeStageId+
                            " slots="+std::to_string(cast[0])+","+std::to_string(cast[1])+","+std::to_string(cast[2])+
                            " active="+std::to_string(st.roarPerformance.ActorsActive());
                        log->write(log->context,GAKU_LOG_INFO,msg.c_str());
                    }
                } else if (standaloneActorStage && st.hifActor.autoCastPending && cast[0]) {
                    st.hifActor.Confirm(cast[0],st.roarPerformance.ActorsActive());
                    if (!st.hifActor.autoCastPending && log && log->write)
                        log->write(log->context,GAKU_LOG_INFO,"[GakuStage] exam auto cast evaluated and active");
                }
            }
            st.roarPerformance.ReportWindRoute(log,st.timeSeconds);
            if (st.venueMarksActive)
                st.roarPerformance.TickVenueMarks(st.il2cpp, input,
                    st.motionOwnsActorPose ? decltype(st.performanceCast){} : st.performanceCast, st.roarOffset);
            if (st.pendingVocalActor && st.performanceCast[0] != st.pendingVocalActor) st.pendingVocalActor = 0;
            if (st.pendingVocalActor && st.roarPerformance.IsBoundActor(0, st.pendingVocalActor)) {
                const auto character = st.roarPerformance.ActorCharacterCode(std::exchange(st.pendingVocalActor, 0));
                if (!character.empty() && character != st.performanceSinger)
                    SwitchStageVocal(st, "vocal-" + character);
            }
            st.motionActorVisibility = st.hideUnboundActors && st.motionOwnsActorPose;
            stall.Mark("actors",GetTickCount64());
            const auto visibilityStart = TickClock::now();
            st.roarPerformance.TickActorVisibility(st.il2cpp,
                input.photography && st.hideUnboundActors && !st.motionActorVisibility,
                &st.performanceCast);
            visibilityMs = std::chrono::duration<double,std::milli>(TickClock::now()-visibilityStart).count();
            const bool actorLightPoseChanged = st.roarPerformance.SyncActorLightAnchors(
                st.il2cpp, input.photography && (tracks & 1u));
            if(!sampleWind) st.roarPerformance.ReleaseFocusBeforeTimeline(st.il2cpp);
            if (backgroundReady && st.roarTimeline.Duration() > 0 &&
                !st.roarTimeline.Seek(st.il2cpp, visualTime, tracks, visualRunning, visualSeek, actorLightPoseChanged,
                    input.photography && st.WantsPresetCamera() && st.roarPerformance.CameraOverlayCount()!=0))
                status = GAKU_STAGE_STATUS_FAILED;
            // Video decoding has its own clock, independent of the preset camera.
            double presentationTime = visualTime;
            if (backgroundReady && movieTrackEnabled && liveRunning && !seeking) {
                const auto nativeTime = st.roarTimeline.LightingDirectorTime(st.il2cpp, 5);
                // The decoder consumes native presentation time for the video gate.
                if (nativeTime >= 0. && std::abs(nativeTime - st.timeSeconds) <= 1. / 30.)
                    presentationTime = nativeTime;
            }
            if (standaloneActorStage && st.examAudio.Ready()) {
                st.examAudio.Tick(st.il2cpp,examAudio && backgroundReady && liveRunning &&
                    status==GAKU_STAGE_STATUS_LOADED,st.PlaybackLoop(),st.roarMuted?0.f:st.roarVolume,
                    std::exchange(st.pendingMusicSeek,-1.),log);
                st.audioStatusPosition=st.examAudio.Position();
                if (st.examAudio.Ended()) {
                    st.musicEndHeld=true;
                    st.roarPlaying=false;
                }
            } else if (st.roarAudio.Ready()) {
                const bool audible=backgroundReady && status == GAKU_STAGE_STATUS_LOADED && liveRunning;
                if (!audible || seeking) st.roarAudio.Playing(false);
                st.roarAudio.Volume(st.roarMuted ? 0.f : st.roarVolume);
                if (seeking && status == GAKU_STAGE_STATUS_LOADED) {
                    if (!st.roarAudio.Seek(st.timeSeconds)) st.roarAudio.Reset();
                }
                st.roarAudio.SetTimelineTime(st.timeSeconds);
                st.roarAudio.Playing(!st.exportingOffline && audible);
                if (!st.roarAudio.Running() || seeking) {
                    st.audioStatusPosition = st.timeSeconds;
                    st.nextAudioStatusSample = 0;
                } else if (input.photography && status == GAKU_STAGE_STATUS_LOADED &&
                           now >= st.nextAudioStatusSample) {
                    st.audioStatusPosition = st.roarAudio.Position();
                    st.nextAudioStatusSample = now + 100;
                }
            }
            if (st.roarLightingReady) st.roarLighting.Apply(st.il2cpp, st.preservePhotography, true);
            if (st.stageLightingReady) st.stageLighting.Apply(st.il2cpp, st.preservePhotography, true);
            const auto equipmentTime = st.roarTimeline.LightingDirectorTime(st.il2cpp, 1);
            const double directionalTime = std::isfinite(equipmentTime) && equipmentTime >= 0.
                ? equipmentTime : st.timeSeconds;
            const double lightTime = st.roarTimeline.LightingDirectorTime(st.il2cpp, 0);
            st.roarPerformance.SetCameraSpotlightsEnabled(st.il2cpp,
                status == GAKU_STAGE_STATUS_LOADED && input.photography && !st.preservePhotography &&
                (tracks & st.roarTimeline.AvailableTracks() & 1u) &&
                (st.lightingGroups & (1u << NativeStageEquipment::Local)),
                std::isfinite(lightTime) && lightTime >= 0. ? lightTime : st.timeSeconds);
            stall.Mark("visibilityAndStage",GetTickCount64());
            st.roarPerformance.TickLighting(st.il2cpp, directionalTime, status == GAKU_STAGE_STATUS_LOADED &&
                input.photography && !st.preservePhotography && (tracks & (1u << 1)) &&
                (st.roarTimeline.AvailableTracks() & (1u << 1)) &&
                (st.lightingGroups & (1u << NativeStageEquipment::Directional)));
            if (st.roarPerformance.LightingProbeRecording())
                st.roarPerformance.TickLightingProbe(st.il2cpp, st.timeSeconds,
                    st.roarTimeline.LightingDirectorTime(st.il2cpp, 0), equipmentTime, visualRunning);
            if (st.roarPerformance.ActorReady() || st.roarPerformance.CameraReady() || st.roarPerformance.StageCameraOutput()) {
                st.roarPerformance.SyncSweatParticles(st.il2cpp,
                    status == GAKU_STAGE_STATUS_LOADED && input.photography);
                st.roarPerformance.TickActorSweat(st.il2cpp, st.host,
                    status == GAKU_STAGE_STATUS_LOADED && input.photography, st.actorSweatEnabled, st.timeSeconds);
                st.roarPerformance.TickStageRenderers(st.il2cpp,
                    input.photography && !st.preservePhotography);
                if (st.requestMotionCamera && input.photography) st.ClaimMotion();
                if (!st.pairedMotion && motion.trackCamera && !st.requestMotionCamera && !st.motionCameraHandoff.request)
                    st.performanceCamera = false;
                if (!st.pairedMotion && st.requestMotionCamera && st.WantsPresetCamera() && input.photography) {
                    StageRuntimeState::MotionCameraHandoff service{};
                    if (!st.motionCameraHandoff.request && st.host.queryService &&
                        st.host.queryService(st.host.hostContext, "gakumotion.camera-handoff", 1,
                            sizeof(service), &service) == GAKU_OK &&
                        service.abiVersion == 1 && service.structSize >= sizeof(service) &&
                        service.request && service.isReleased && service.request(1)) {
                        st.motionCameraHandoff = service;
                        st.motionCameraDeadline = now + 3000;
                    }
                    st.requestMotionCamera = false;
                }
                const bool waitingForMotion = st.WantsPresetCamera() && input.photography &&
                    ((st.pairedMotion && st.requestMotionCamera) ||
                    (st.motionCameraHandoff.isReleased && !st.motionCameraHandoff.isReleased()));
                if (waitingForMotion && !st.motionCameraDeadline) st.motionCameraDeadline = now + 3000;
                if (!waitingForMotion) st.motionCameraDeadline = 0;
                if (waitingForMotion && now >= st.motionCameraDeadline) {
                    st.performanceCamera = false;
                    st.performanceError = "Motion 未能释放相机。请再次点击使用场景预设镜头。";
                }
                const bool presetWanted = st.WantsPresetCamera() && input.photography && !waitingForMotion;
                stall.Mark("lightingAndEffects",GetTickCount64());
                if (!st.roarPerformance.TickCamera(st.il2cpp, st.host,
                        presetWanted, st.performanceLiveZoom,
                        st.performanceLiveDepth, !st.exportingOffline && st.performanceLetterbox, input.ownerScene,
                        standaloneActorStage ? actorTime : visualTime,
                        standaloneActorStage ? st.hifActor.motion : -1, st.roarOffset,
                        standaloneActorStage ? !actorPaused : visualRunning, visualSeek,
                        &st.roarTimeline)) {
                    st.performanceCamera = false;
                    const auto* reason = st.roarPerformance.CameraFailure();
                    st.performanceError = reason ? reason : "演出镜头接管或采样失败，已交还摄影相机。";
                    if (log && log->write) log->write(log->context, GAKU_LOG_WARNING, st.performanceError);
                } else if (!input.photography) {
                    st.performanceCamera = false;
                }
                stall.Mark("camera",GetTickCount64());
                st.roarPerformance.TickActorProps(st.il2cpp,
                    status == GAKU_STAGE_STATUS_LOADED && input.photography,
                    st.actorPropsEnabled,
                    standaloneActorStage ? actorTime + st.hifActor.motion * hifDuration : st.timeSeconds,
                    standaloneActorStage ? st.hifActor.motion * hifDuration : 0.,
                    standaloneActorStage ? hifDuration : 0., actorSeek);
            }
            st.roarPerformance.AlignWaterEffects(st.il2cpp);
            if(!st.roarTimeline.FinishCameraEffects(st.il2cpp))
                st.performanceError="原生镜头特效采样失败。";
            st.roarPerformance.SampleWaterEffects(st.il2cpp,st.timeSeconds,
                input.photography && backgroundReady && (tracks & st.roarTimeline.AvailableTracks() & (1u<<2)),seeking);
            st.nativeOcclusionTestApplied = st.roarPerformance.ApplyNativeOcclusionTest(st.il2cpp,
                st.nativeOcclusionTest && (st.activeStageId == "env_3d_live_hume002-00-noon" ||
                    st.activeStageId == "env_3d_live_all002-00-noon" ||
                    st.activeStageId == "env_3d_live_unit002-00-night"),
                st.activeStageId == "env_3d_live_hume002-00-noon" ||
                st.activeStageId == "env_3d_live_unit002-00-night");
            st.roarPerformance.TickBackground(st.il2cpp,
                input.photography && movieTrackEnabled && backgroundReady, presentationTime,
                visualRunning && backgroundReady, visualSeek);
            const auto& movies = st.roarPerformance.BackgroundMovies();
            const auto activeMovie = movies.Selected();
            // Roar's close-up uses the city film as its entire background. Keep the actor and
            // performance scene rendered while the mounted venue is suppressed for this shot.
            const bool cityCloseup = st.activeStageId == "env_3d_live_jsna006-00-noon" &&
                st.performanceCamera && st.roarPerformance.StageCameraOutput() &&
                presentationTime >= 120.30 && presentationTime < 122.20 && activeMovie >= 0 &&
                movies.Players()[activeMovie].name == "mov_live_jsna-006_07.usm";
            const auto hiddenStageMeshes = st.runner.HideStageForShot(st.il2cpp, cityCloseup,
                st.roarRunner.mountedSceneHandle);
            constexpr unsigned venueLightEffects = (1u << NativeStageEquipment::Laser) |
                (1u << NativeStageEquipment::Beam) | (1u << NativeStageEquipment::Flare) |
                (1u << NativeStageEquipment::Projection);
            const unsigned shotLighting = cityCloseup ? st.lightingGroups & ~venueLightEffects : st.lightingGroups;
            const bool gobo02TrackEnabled = st.roarTimeline.Gobo02TrackEnabled();
            const auto actorBounds = st.stageEquipment.GoboRangeBound() && gobo02TrackEnabled && input.photography &&
                !st.preservePhotography ? st.roarPerformance.ActorLightBounds(st.il2cpp) :
                std::vector<std::array<float, 6>>{};
            st.stageEquipment.Apply(st.il2cpp, st.preservePhotography ? 0 : shotLighting, gobo02TrackEnabled, actorBounds);
            const auto now = GetTickCount64();
            const bool cadenceDue = liveRunning && movies.GameTickFps() > 0. &&
                now >= st.nextBackgroundLog + 1500;
            if (log && log->write && (activeMovie != st.loggedBackgroundPlayer ||
                (activeMovie >= 0 && now >= st.nextBackgroundLog &&
                    (st.loggedBackgroundStatus != movies.Status() || cadenceDue)))) {
                st.loggedBackgroundPlayer = activeMovie;
                st.loggedBackgroundStatus = movies.Status();
                st.nextBackgroundLog = now + 500;
                const auto message = "[GakuStage] Background video: stageTime=" + std::to_string(st.timeSeconds) +
                    " source=" + (activeMovie < 0 ? std::string("none") : movies.Players()[activeMovie].name) +
                    " status=" + movies.Status() + " expected=" + std::to_string(movies.ExpectedFrame()) +
                    " displayed=" + std::to_string(activeMovie < 0 ? -1 : movies.Players()[activeMovie].frame) +
                    " cutTime=" + std::to_string(movies.ActiveCut()) +
                    " outputTime=" + std::to_string(presentationTime) +
                    " frameMap=" + (activeMovie < 0 ? "none" : movies.Players()[activeMovie].movieInfoReady ?
                        "native" : movies.ExpectedFrame() >= 0 ? "source_header" : "pending") +
                    " stageTicksPerSecond=" + std::to_string(movies.GameTickFps()) +
                    " movieFramesPerSecond=" + std::to_string(movies.MovieFrameFps()) +
                    " presentationTime=" + std::to_string(st.roarTimeline.LightingDirectorTime(st.il2cpp, 5)) +
                    " masterTime=" + std::to_string(st.roarTimeline.MasterTime(st.il2cpp)) +
                    " masterMode=" + std::to_string(st.roarTimeline.MasterClockMode(st.il2cpp)) +
                    " masterState=" + std::to_string(st.roarTimeline.MasterPlayState(st.il2cpp)) +
                    " masterCorrections=" + std::to_string(st.roarTimeline.MasterCorrections()) +
                    " prepareAttempts=" + std::to_string(activeMovie < 0 ? 0 : movies.Players()[activeMovie].prepareAttempts) +
                    " decoderStatus=" + std::to_string(activeMovie < 0 ? -1 : movies.Players()[activeMovie].decoderStatus) +
                    " actorProps=" + st.roarPerformance.ActorPropsStatus() +
                    " hiddenStageMeshes=" + std::to_string(hiddenStageMeshes) +
                    " output=" + (st.roarPerformance.StageCameraOutput() ? "stage" : "photo") +
                    " canvas=" + st.roarPerformance.BackgroundStatus();
                log->write(log->context, GAKU_LOG_INFO, message.c_str());
            }
            st.roarPerformance.TickTitanOverlay(st.il2cpp, input.photography &&
                (st.roarTimeline.AvailableTracks() & tracks & RoarTimeline::titanTrack));
            const bool overlay = input.photography && st.subtitleOverlayEnabled && st.subtitlesEnabled;
            const auto original = overlay ? SubtitleAt(st) : std::string{};
            const auto chinese = overlay && st.subtitleChineseEnabled ? SubtitleTranslation(st, original) : std::string{};
            st.roarPerformance.TickSubtitleOverlay(st.il2cpp, input.ownerScene, overlay,
                SubtitleDisplayText(original), SubtitleDisplayText(chinese),
                st.subtitleOriginalStyle, st.subtitleChineseStyle,
                std::filesystem::path(st.assetsDir) / L"gkamsZHFontMIX.otf");
            st.roarPerformance.TickStageShadows(st.il2cpp, input.photography && !st.preservePhotography);
            st.movie.Observe(st.timeSeconds,backgroundReady && status==GAKU_STAGE_STATUS_LOADED && liveRunning,recordingEnd);
            if (holdFinalFrame && status == GAKU_STAGE_STATUS_LOADED) {
                st.runner.PauseEndParticles(st.il2cpp);
                st.roarRunner.PauseEndParticles(st.il2cpp);
                st.roarEndHeld = true;
                if (log && log->write) {
                    const auto message = "[GakuStage] Live held final picture at " + std::to_string(st.timeSeconds);
                    log->write(log->context, GAKU_LOG_INFO, message.c_str());
                }
            }
        }
        if (status == GAKU_STAGE_STATUS_FAILED) {
            st.prerender={};
            st.roarFailed = true;
            st.venueMarksActive = false;
            st.roarPlaying = false;
            st.vocalCut.Clear();
            st.roarAudio.Playing(false);
            st.durationSeconds = 0.f;
            st.performanceCast = {};
            st.performanceCamera = false;
            st.roarPerformance.Reset(st.il2cpp);
            st.stageEquipment.Reset(st.il2cpp);
            st.roarRunner.RequestUnmount();
            if (st.runner.venue.OwnsTransition()) {
                st.performanceError = st.liveBinder.Error() ? st.liveBinder.Error() :
                    "演出时间轴或轨道绑定失败，已停止演出并请求恢复摄影背景。";
                st.runner.RequestUnmount();
                st.requirePhotographyInput = false;
                st.mountStatus = GAKU_STAGE_STATUS_LOADING;
                return;
            }
            st.performanceError = "演出预设加载失败。舞台场景仍可用。";
            status = GAKU_STAGE_STATUS_LOADED;
            if (log && log->write) log->write(log->context, GAKU_LOG_WARNING,
                "[GakuStage] Performance timeline failed; unloading companion and retaining the stage scene.");
        }
    }
    if (status == GAKU_STAGE_STATUS_LOADED && !st.runner.wantUnmount) {
        const auto expectedSky = st.sourceKind == GAKU_STAGE_SOURCE_NATIVE_LIVE
            ? NativeStageSky::DedicatedMaterial(st.activeStageId) : std::wstring_view{};
        const bool useStageEnvironment = input.photography &&
            (st.sourceKind == GAKU_STAGE_SOURCE_NATIVE_LIVE || st.sourceKind == GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE);
        st.stageProbes.Apply(st.il2cpp, useStageEnvironment ? st.runner.mountedSceneHandle : 0,
            st.originalEnvironmentScene);
        st.stageProbes.Configure(st.il2cpp, st.host, useStageEnvironment ? st.runner.mountedSceneHandle : 0,
            st.originalEnvironmentScene, input.ownerScene);
        st.stageSky.Apply(st.il2cpp, st.runner.hiddenBackgroundScene,
            st.runner.mountedSceneHandle, expectedSky, st.roarPerformance.RenderCamera(st.il2cpp));
    } else {
        st.stageProbes.Clear(st.il2cpp);
        st.stageSky.Clear(st.il2cpp);
    }
    if (input.photography && !st.wasInPhotography) {
        if (!st.muteSceneBgm) {
            st.muteSceneBgm = true;
            st.sceneBgmAutoOpened = true;
        } else {
            st.sceneBgmAutoOpened = false;
        }
    } else if (!input.photography && st.wasInPhotography) {
        if (st.sceneBgmAutoOpened) {
            st.muteSceneBgm = false;
            st.sceneBgmAutoOpened = false;
        }
    }
    if (!st.WantsPresetCamera() || !input.photography) st.ReleaseMotionCamera();
    st.wasInPhotography = input.photography;
    if (!input.photography || status != GAKU_STAGE_STATUS_LOADED ||
        st.roarRunner.step != LiveBundleMountRunner::Step::Active || !st.roarTimeline.MonitorVideoCount()) {
        st.monitorStatusFrame = -1;
        st.nextMonitorStatusSample = 0;
    } else if (now >= st.nextMonitorStatusSample) {
        st.monitorStatusFrame = st.roarTimeline.MonitorVideoFrame(st.il2cpp);
        st.nextMonitorStatusSample = now + 100;
    }
    void* stageCamera = free.active ? free.leasedCamera :
        st.show.output.Visible() ? st.show.output.Output(il) :
        st.roarPerformance.StageCameraOutput() ? st.roarPerformance.RenderCamera(il) : nullptr;
    if(!st.externalProfileId.empty() && status==GAKU_STAGE_STATUS_LOADED && input.photography && !st.runner.wantUnmount){
        st.show.SetDuration(st.durationSeconds>0?st.durationSeconds:st.performanceDuration);
        st.show.ApplyGeneral(il,st.timeSeconds);
    }
    if (st.sourceKind == GAKU_STAGE_SOURCE_NONE || status == GAKU_STAGE_STATUS_FAILED)
        st.photographyUi.Release(il, input.ownerScene);
    else if (status == GAKU_STAGE_STATUS_LOADED && input.photography && !st.runner.wantUnmount)
        st.photographyUi.Loaded(il, input.ownerScene, now);
    st.antialiasing.Tick(il,stageCamera,now);
    const bool filterAO=input.photography && st.hideUnboundActors && !st.motionActorVisibility &&
        status==GAKU_STAGE_STATUS_LOADED && !st.runner.wantUnmount && st.roarPerformance.HiddenActorRendererCount();
    if (filterAO) {
        standaloneActorAO.Ensure(st);
        st.hiddenAOThread.store(GetCurrentThreadId());
    } else {
        st.hiddenAOThread.store(0);
        st.actorAODraws=st.hiddenAOSkips=0;
    }
    const bool isolatePhoto=input.photography && st.muteSceneBgm && st.ExamActorTrack() &&
        status==GAKU_STAGE_STATUS_LOADED && !st.runner.wantUnmount;
    st.photographyAudio.VoiceGate(il,st.host,isolatePhoto,log);
    st.photographyAudio.Tick(il,isolatePhoto,log);
    if ((!input.photography || status==GAKU_STAGE_STATUS_FAILED || st.runner.wantUnmount ||
         !st.ExamActorTrack()) && (st.examAudio.Pending() || st.examAudio.Ready()))
        st.examAudio.Retire(il);
    const bool separateExam=st.examAudio.Ready() && input.photography;
    st.examAudio.Scene(il,separateExam && st.muteSceneBgm);
    st.sceneBgm.Tick(il,st.muteSceneBgm,log,separateExam);
    // Wall time includes lock wait and pacing. Report it separately from frame time.
    if (log && log->write && input.photography && st.roarPerformance.ActorsActive()) {
        static unsigned samples{};
        static double total{}, peak{}, masks{}, maskPeak{};
        // Sample the Unity thread only at window boundaries. Off-CPU time
        // includes preemption, presentation waits and frame pacing.
        const auto cpuTime = []() -> unsigned long long {
            FILETIME created{}, exited{}, kernel{}, user{};
            if (!GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user)) return 0;
            const auto ticks=[](FILETIME t) { return (static_cast<unsigned long long>(t.dwHighDateTime)<<32) | t.dwLowDateTime; };
            return ticks(kernel)+ticks(user);
        };
        static auto cpuStart = cpuTime();
        static auto previous = tickEntered, start = tickEntered;
        const auto end = TickClock::now();
        if (tickEntered - previous > std::chrono::seconds(1)) {
            samples=0; total=peak=masks=maskPeak=0; start=tickEntered; cpuStart=cpuTime();
        }
        previous=tickEntered;
        const double ms=std::chrono::duration<double,std::milli>(end-tickEntered).count();
        total+=ms; peak=(std::max)(peak,ms); masks+=visibilityMs; maskPeak=(std::max)(maskPeak,visibilityMs);
        ++samples;
        if (end-start >= std::chrono::seconds(3)) {
            const auto cpuEnd=cpuTime();
            const double wall=std::chrono::duration<double,std::milli>(end-start).count()/samples;
            const double cpu=cpuStart && cpuEnd>=cpuStart ? (cpuEnd-cpuStart)/10000.0/samples : -1.0;
            cpuStart=cpuEnd;
            char line[320]{};
            std::snprintf(line,sizeof(line),
                "[GakuStage] tick samples=%u intervalMs=%.3f threadCpuMs=%.3f offCpuMs=%.3f avgMs=%.3f peakMs=%.3f visibilityMs=%.3f visibilityPeakMs=%.3f sleeping=%zu motion=%d",
                samples,wall,cpu,cpu<0?-1.0:(std::max)(0.0,wall-cpu),total/samples,peak,masks/samples,maskPeak,st.roarPerformance.SleepingActorCount(),int(st.motionActorVisibility));
            log->write(log->context,GAKU_LOG_INFO,line);
            samples=0; total=peak=masks=maskPeak=0; start=end;
        }
    }
    st.ownsPhotographyBackground.store(status > 0 || st.runner.mountedSceneHandle || st.runner.opHandle ||
        st.roarRunner.mountedSceneHandle || st.roarRunner.opHandle);
    if (st.sourceKind != GAKU_STAGE_SOURCE_NONE || st.mountStatus == GAKU_STAGE_STATUS_LOADING) {
        st.mountStatus = static_cast<GakuStageMountStatus>(status);
        st.enabled = status > 0;
        if (!st.enabled) st.timelineMemory.reset();
    }
}

static void StageShutdown(void*) {
    {
        auto& st=State();
        std::lock_guard lock(st.mutex);
        st.captureShutdown=true;
        st.coverUpdates.Shutdown();
    }
    State().motionCapture.Close(State().host);
    State().photographyAudio.VoiceGate(State().il2cpp,State().host,false,nullptr);
    standaloneActorAO.Close();
    State().captureDirectory.Close();
    movieRenderHook.Close();
    Swing::Shutdown();
    State().movie.Close(State().host);
    if(State().il2cpp.ready)State().frameRate.upscaler.Release(State().il2cpp);
    if(State().il2cpp.ready)State().frameRate.RestoreScale(State().il2cpp);
    State().photo.Close(State().host);
    StagePresent::Instance().Close();
    if (State().il2cpp.ready) State().frameRate.Tick(State().il2cpp,false,GetTickCount64());
    if (State().il2cpp.ready) State().antialiasing.Release(State().il2cpp);
    State().freeCamera.Shutdown();
    State().cacheRepair.Wait();
    State().timelineMemory.reset();
    State().roarRunner.timelineMemory.reset();
    State().ReleaseMotionCamera();
    State().roarPerformance.ShutdownLightingProbe();
    if (State().il2cpp.ready) {
        State().photographyUi.Release(State().il2cpp, State().photographyUi.owner);
        State().runner.observer.Resume(State().il2cpp, nullptr);
        State().runner.ReleaseEndParticles(State().il2cpp);
        State().roarRunner.ReleaseEndParticles(State().il2cpp);
        State().photographyAudio.Tick(State().il2cpp,false,nullptr);
        State().examAudio.Shutdown(State().il2cpp);
        State().sceneBgm.Release(State().il2cpp, nullptr, false);
        State().runner.FreeHandle(State().il2cpp, State().exitSweep);
        State().stageProbes.Shutdown(State().il2cpp);
        State().stageSky.Clear(State().il2cpp);
        RestoreOriginalEnvironment(State());
        State().show.Reset(State().il2cpp);
        State().meniGeometry.Reset(State().il2cpp);
        State().cachedAudio.Cancel();
        State().initialAudioDownload = {};
        State().cachedVocal.Cancel();
        State().pendingVocal.reset();
        State().requestedVocalVersion.reset();
        State().vocalCut.Clear();
        State().roarAudio.Reset();
        State().roarPerformance.Reset(State().il2cpp);
        State().liveBinder.Retire(State().il2cpp,nullptr,true);
        State().roarTimeline.Reset(State().il2cpp);
        State().stageEquipment.Reset(State().il2cpp);
        State().roarLighting.Reset(State().il2cpp);
        State().stageLighting.Reset(State().il2cpp);
    }
    UnmountStageImpl();
}

}  // namespace GakuStage

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        GakuStage::g_selfModule = hinstDLL;
        DisableThreadLibraryCalls(hinstDLL);
    }
    return TRUE;
}

extern "C" GAKU_PLUGIN_EXPORT GakuStatus GakuPlugin_Query(
    uint32_t requestedAbi, uint32_t outputSize, GakuPluginDescriptor* output) {
    if (requestedAbi != GAKU_ABI_VERSION) return GAKU_E_VERSION;
    if (!output) return GAKU_E_INVALID_ARGUMENT;
    if (outputSize < sizeof(GakuPluginDescriptor)) return GAKU_E_SIZE;
    std::memset(output, 0, sizeof(GakuPluginDescriptor));
    output->abiVersion = GAKU_ABI_VERSION;
    output->structSize = sizeof(GakuPluginDescriptor);
    output->id = GakuStage::kPluginId;
    output->name = GakuStage::kPluginName;
    output->version = GakuStage::kPluginVersion;
    output->activate = &GakuStage::StageActivate;
    output->onRuntimeReady = &GakuStage::StageRuntimeReady;
    output->onTick = &GakuStage::StageTick;
    output->onActorTick = &GakuStage::StageActorTick;
    output->shutdown = &GakuStage::StageShutdown;
    return GAKU_OK;
}

extern "C" GAKU_PLUGIN_EXPORT const GakuStageServiceV1* GakuStage_GetServiceV1() {
    return &GakuStage::g_service;
}


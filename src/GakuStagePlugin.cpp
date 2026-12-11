#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

#include "../include/GakuPlugin.h"
#include <GakuActorsCamera.h>
#include "../include/GakuWebPanel.h"
#include "../include/GakuStageApi.h"
#include "../include/GakuAutoToolsRegistry.h"
#include "StagePhotographyScene.hpp"
#include "../include/GakuStageSceneOwnership.h"
#include "../include/GakuStageMotionInput.h"
#include "../include/GkJsonLite.hpp"
#include "UnityStageRuntime.hpp"
#include "StagePaths.hpp"
#include "ExternalPackages.hpp"
#include "NativeStageDownload.hpp"
#include "StageOctoCacheRepair.hpp"
#include "MeniGeometryRuntime.hpp"
#include "RoarTimeline.hpp"
#include "NativeStageAudio.hpp"
#include "CachedStageAudio.hpp"
#include "SceneBgmSuppressor.hpp"
#include "NativePerformance.hpp"
#include "PhotographyLighting.hpp"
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

constexpr char kPluginVersion[] = "1.4.0";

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
    bool measureStageRender{};
    bool measureCameraSamples{};
    std::mutex mutex;
    GakuStageSourceKind sourceKind = GAKU_STAGE_SOURCE_NONE;
    GakuStageMountStatus mountStatus = GAKU_STAGE_STATUS_IDLE;
    bool enabled = false;
    bool requirePhotographyInput = false;
    std::atomic<bool> ownsPhotographyBackground{false};
    ULONGLONG motionHandoffStarted = 0;
    ULONGLONG backgroundMissingSince = 0;
    uint64_t externalOwnerSession = 0;
    int32_t externalOwnerScene = 0;
    bool gradeEnabled = true;
    bool actorAmbientEnabled = true;
    bool contactShadowsEnabled = true;
    float timeSeconds = 0.0f;
    float durationSeconds = 0.0f;
    float shadowSize = 1.0f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    float offsetZ = 0.0f;
    float yawDegrees = 0.0f;
    std::string activeStageId;
    std::string activeAssetKey;
    UnityIl2CppBridge il2cpp;
    LiveBundleMountRunner runner;
    LiveBundleMountRunner roarRunner;
    RoarTimeline roarTimeline;
    NativePerformance roarPerformance;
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
    std::unordered_map<std::string, std::string> subtitleTranslations;
    std::string subtitleStyleJson = "{}";
    GakuMotion::jsonlite::Value performanceProfile;
    std::string performanceAudio;
    std::string performanceAudioVersion, performanceSinger;
    bool autoVocalActor = true;
    bool hideUnboundActors = true;
    bool motionActorVisibility = false;
    bool motionOwnsActorPose = false;
    int pendingVocalActor{};
    float performanceDuration = 0;
    std::array<int, nativeActorSlots> performanceCast{};
    std::array<PerformerPlacement, nativeActorSlots> performancePlacements{};
    bool performanceCamera = false;
    struct MotionCameraHandoff {
        uint32_t abiVersion, structSize;
        uint32_t (*request)(uint32_t);
        uint32_t (*isReleased)();
    } motionCameraHandoff{};
    uint64_t motionCameraDeadline{};
    bool requestMotionCamera = false;
    void ReleaseMotionCamera() {
        if (motionCameraHandoff.request) motionCameraHandoff.request(0);
        motionCameraHandoff = {};
        motionCameraDeadline = 0;
        requestMotionCamera = false;
    }
    bool freeCameraWaitingForStage = false;
    bool presetCameraSuspended = false;
    bool WantsPresetCamera() const { return performanceCamera && !presetCameraSuspended; }
    const char* freeCameraHandoffError = nullptr;
    bool nativeOcclusionTest = false;
    bool nativeOcclusionTestApplied = false;
    bool performanceLiveZoom = true;
    bool performanceLiveDepth = true;
    bool performanceLetterbox = false;
    ActorSlotSwitches freezePausedHead = allActorSlotsEnabled;
    ActorSlotSwitches performanceStagePupils = allActorSlotsEnabled;
    const char* performanceError = nullptr;
    RoarAudio roarAudio;
    double audioStatusPosition = 0;
    ULONGLONG nextAudioStatusSample = 0;
    int64_t monitorStatusFrame = -1;
    ULONGLONG nextMonitorStatusSample = 0;
    std::optional<bool> pendingGobo02Track;
    PhotographyLighting originalEnvironmentLighting;
    PhotographyLighting originalActorLighting;
    PhotographyLighting originalBackgroundColliders;
    bool originalBackgroundCollidersReady = false;
    bool suppressOriginalColliders = false;
    int32_t originalEnvironmentScene = 0;
    int32_t originalPhotographyOwnerScene = 0;
    bool originalEnvironmentLightingReady = false;
    bool suppressOriginalEnvironment = true;
    bool suppressOriginalActorLighting = true;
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
    bool wasInPhotography = false;
    bool sceneBgmAutoOpened = false;
    SceneBgmSuppressor sceneBgm;
    bool roarMuted = false;
    bool roarLoop = false;
    float roarVolume = 1.f;
    bool roarSeekPending = false;
    GakuMotion::jsonlite::Value venueProfile;
    bool venueMarksActive{};
    bool roarActorSeekPending = false;
    struct HifActorClock {
        int motion{}, mark{}, appliedMark{-1};
        double time{}, offset{}, sampled{};
        bool follow{true}, playing{}, changed{};
    } hifActor;
    int loggedBackgroundPlayer = -1;
    std::string_view loggedBackgroundStatus{};
    ULONGLONG nextBackgroundLog{};
    unsigned roarTracks = RoarTimeline::allTracks;
    std::string roarBundle;
    bool roarFailed = false;
    bool roarPlaying = false;
    bool roarEndHeld = false;
    std::array<float, 3> roarOffset{};
    ExternalPackages packages;
    NativeStageDownload nativeDownload;
    StageOctoCacheRepair cacheRepair;
    meni::GeometryRuntime meniGeometry;
    bool useMeniGeometry = false;
    bool meniPlaying = false;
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

static std::string SubtitleAt(const StageRuntimeState& st) {
    const auto* subtitles = st.performanceProfile.Find("subtitleCues");
    if (!st.subtitlesEnabled || !subtitles || !subtitles->IsArray()) return {};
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
    const auto translated = st.subtitleTranslations.find(original.substr(begin, end - begin + 1));
    return translated != st.subtitleTranslations.end() ? translated->second : std::string{};
}

static std::string SubtitleLineBreaks(std::string text) {
    for (size_t pos = 0; (pos = text.find("<br>", pos)) != std::string::npos; ++pos)
        text.replace(pos, 4, "\n");
    return text;
}

static void InitDirectories(HMODULE selfModule) {
    wchar_t pathBuf[MAX_PATH * 2]{};
    DWORD len = GetModuleFileNameW(selfModule, pathBuf, static_cast<DWORD>(std::size(pathBuf)));
    if (len == 0 || len >= std::size(pathBuf)) return;
    std::filesystem::path dllPath(pathBuf);
    std::filesystem::path pluginsDir = dllPath.parent_path();
    auto& st = State();
    st.pluginsDir = pluginsDir.wstring();
    st.uiDir = InstalledStagePath(pluginsDir / L"GakuStage/UI", pluginsDir / L"GakuStage.UI").wstring();
    st.assetsDir = StageAssetsPath(pluginsDir).wstring();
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
    if (!version.empty() && IsStageVocalVersion(version)) return std::string(version.substr(6));
    const auto resource = profile.StringPath("vocalResource", "");
    const auto end = resource.find("_true");
    if (end == std::string::npos || end < 5 || resource[end - 5] != '-') return {};
    return resource.substr(end - 4, 4);
}

static bool CommitStageVocal(StageRuntimeState& st, const std::string& version, const std::string& audio,
                             const GakuMotion::jsonlite::Value& profile, RoarAudio& replacement) {
    const bool running = st.roarAudio.Running() && st.roarPlaying;
    float clock = st.timeSeconds;
    if (running && !st.roarSeekPending && st.roarAudio.HasBuffer())
        clock = std::max(clock, static_cast<float>(st.roarAudio.Position()));
    clock = std::clamp(clock, 0.f, st.durationSeconds);
    replacement.Volume(0.f);
    if (!replacement.Seek(clock) || (running && !replacement.Playing(true))) return false;

    st.cachedAudio.Cancel();
    st.initialAudioDownload = {};
    st.cachedAudioPending = false;
    st.roarAudio.Swap(replacement);
    replacement.Reset();
    st.roarAudio.Volume(st.roarMuted ? 0.f : st.roarVolume);
    st.timeSeconds = clock;
    st.performanceAudio = audio;
    st.performanceAudioVersion = version;
    st.performanceSinger = VocalCharacter(profile, version);
    st.roarPerformance.ReadVocalFaceChoices(profile);
    st.roarAudioAttempted = true;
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

static bool SwitchStageVocal(StageRuntimeState& st, std::string_view version) {
    if (!IsStageVocalVersion(version) || st.sourceKind != GAKU_STAGE_SOURCE_NATIVE_LIVE ||
        st.roarRunner.step != LiveBundleMountRunner::Step::Active || st.performanceDuration <= 0.f)
        return false;
    if (!version.empty() && ResolveBundleFullPath(st.activeAssetKey + "-" + std::string(version) +
            ".performance.json").empty()) {
        const auto base = ResolveBundleFullPath(st.activeAssetKey + ".performance.json");
        GakuMotion::jsonlite::Value profile;
        std::string error;
        if (base.empty() || !GakuMotion::jsonlite::ParseFile(base, profile, error) ||
            VocalCharacter(profile, {}) != version.substr(6)) return false;
        version = {};
    }
    if (st.pendingVocal && st.pendingVocal->version == version) return true;
    if (st.performanceAudioVersion == version && st.roarAudio.Ready()) {
        st.cachedVocal.Cancel();
        st.pendingVocal.reset();
        return true;
    }
    const auto suffix = version.empty() ? std::string{} : "-" + std::string(version);
    const auto path = ResolveBundleFullPath(st.activeAssetKey + suffix + ".performance.json");
    GakuMotion::jsonlite::Value profile;
    std::string error;
    if (path.empty() || !GakuMotion::jsonlite::ParseFile(path, profile, error) ||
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
        const bool committed = CommitStageVocal(st, std::string(version), audio, profile, native);
        st.roarActorSeekPending |= committed;
        return committed;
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
            st.roarActorSeekPending = true;
            if (log && log->write) log->write(log->context, GAKU_LOG_INFO,
                "[GakuStage] Downloaded native vocal committed.");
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
        st.roarActorSeekPending = true;
        if (log && log->write) log->write(log->context, GAKU_LOG_INFO,
            (std::string("[GakuStage] Vocal switch committed from ") + (cached ? "Octo: " : "WAV: ") +
            (pending.version.empty() ? "default" : pending.version)).c_str());
    } else {
        st.performanceError = kVocalSwitchError;
        if (log && log->write)
            log->write(log->context, GAKU_LOG_WARNING, "[GakuStage] Vocal switch failed; continuing the current audio.");
    }
}

static bool MountNativeStageVersion(const char* assetKey, std::string_view variant) {
    if (variant.size() > 40 || !std::all_of(variant.begin(), variant.end(), [](char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-';
    })) return false;
    if (!assetKey || !assetKey[0]) return false;
    auto& st = State();
    std::lock_guard<std::mutex> lock(st.mutex);
    std::string resolved = ResolveBundleFullPath(std::string(assetKey) + ".bundle");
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
    float performanceDuration = 0;
    GakuMotion::jsonlite::Value performanceProfile;
    const auto suffix = variant.empty() ? std::string{} : "-" + std::string(variant);
    const auto profilePath = ResolveBundleFullPath(std::string(assetKey) + suffix + ".performance.json");
    GakuMotion::jsonlite::Value profile;
    std::string profileError;
    if (!profilePath.empty() && GakuMotion::jsonlite::ParseFile(profilePath, profile, profileError) &&
        profile.IntPath("version", 0) == 1 && profile.StringPath("stage", "") == assetKey) {
        const auto timeline = profile.StringPath("timeline", "");
        const float duration = profile.FloatPath("durationSeconds", 0.f);
        if (timeline.ends_with(".bundle") && std::isfinite(duration) && duration > 0 && duration <= 3600) {
            bundle = ResolveBundleFullPath(timeline);
            if (!bundle.empty()) {
                performanceDuration = duration;
                audio = ResolveBundleFullPath(profile.StringPath("audio", ""));
                performanceProfile = std::move(profile);
            }
        }
    }
    if (!variant.empty() && (bundle.empty() ||
        performanceProfile.StringPath("performanceVersion", "") != variant ||
        (audio.empty() && !NativeStageAudio::HasSource(st.pluginsDir, assetKey, variant) &&
         !CachedStageAudio::HasSource(st.pluginsDir, assetKey, variant)))) return false;
    st.venueProfile = {};
    const auto venuePath = ResolveBundleFullPath(std::string(assetKey) + ".venue.json");
    GakuMotion::jsonlite::Value venue;
    if (!venuePath.empty() && GakuMotion::jsonlite::ParseFile(venuePath, venue, profileError) &&
        venue.IntPath("version", 0) == 1 && venue.StringPath("stage", "") == assetKey)
        st.venueProfile = std::move(venue);
    st.roarBundle = std::move(bundle);
    st.performanceDuration = performanceDuration;
    st.performanceAudio = std::move(audio);
    st.performanceProfile = std::move(performanceProfile);
    st.performanceAudioVersion = variant;
    st.hifActor = {};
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
    st.roarPlaying = false;
    st.roarSeekPending = false;
    st.roarActorSeekPending = false;
    st.roarTracks = RoarTimeline::allTracks;
    st.requirePhotographyInput = true;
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
    st.activeStageId = assetKey;
    st.nativeOcclusionTest = st.nativeOcclusionTestApplied = false;
    st.activeAssetKey = assetKey;
    st.ownsPhotographyBackground.store(true);
    const auto resolvedPath = std::filesystem::path(std::u8string(resolved.begin(), resolved.end()));
    st.runner.RequestMount(resolved, resolvedPath.parent_path() == std::filesystem::path(st.assetsDir) ||
        resolvedPath.parent_path() == std::filesystem::path(st.pluginsDir) / L"GakuStage.Assets");
    st.mountStatus = GAKU_STAGE_STATUS_LOADING;
    return true;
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
    // Older installations may still have standalone Unity bundles in the legacy directory.
    const std::filesystem::path roots[]{std::filesystem::path(st.assetsDir), plugins / L"GakuStage.Assets",
        plugins / L"GakuStage/ExternalStage", plugins / L"GakuStage.ExternalStage",
        plugins / L"GakuMotion.ExternalStage"};
    for (const auto& root : roots) {
        const auto candidate = root / file;
        if (std::filesystem::is_regular_file(candidate, error)) {
            const auto utf8 = candidate.u8string();
            return {utf8.begin(), utf8.end()};
        }
    }
    return {};
}

static bool MountResolvedExternalBundle(const char* bundlePath, const std::string& resolved,
                                        bool requirePhotographyInput, bool meniGeometry) {
    if (resolved.empty()) return false;
    auto& st = State();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.roarBundle.clear();
    st.performanceCast = {};
    st.performancePlacements = {};
    st.performanceCamera = false;
    st.performanceError = nullptr;
    st.roarFailed = false;
    st.roarEndHeld = false;
    st.roarPlaying = false;
    st.roarSeekPending = false;
    st.roarActorSeekPending = false;
    st.roarTracks = RoarTimeline::allTracks;
    st.requirePhotographyInput = requirePhotographyInput;
    st.useMeniGeometry = meniGeometry;
    st.meniPlaying = false;
    st.timeSeconds = 0.0f;
    st.durationSeconds = meniGeometry ? meni::duration : 0.0f;
    st.runner.expectedBackground = 0;
    st.motionHandoffStarted = 0;
    st.backgroundMissingSince = 0;
    st.externalOwnerSession = 0;
    st.externalOwnerScene = 0;
    st.sourceKind = GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE;
    st.enabled = true;
    st.activeStageId = bundlePath;
    st.activeAssetKey = resolved;
    st.ownsPhotographyBackground.store(true);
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
    return MountExternalBundle(bundlePath, false);
}

static bool UnmountStageImpl() {
    auto& st = State();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.enabled = false;
    st.roarBundle.clear();
    st.performanceCast = {};
    st.performancePlacements = {};
    st.performanceCamera = false;
    st.performanceError = nullptr;
    st.roarFailed = false;
    st.roarEndHeld = false;
    st.roarPlaying = false;
    st.roarSeekPending = false;
    st.roarActorSeekPending = false;
    st.roarTracks = RoarTimeline::allTracks;
    st.requirePhotographyInput = false;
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
    outSnapshot->enabled = st.enabled;
    outSnapshot->gradeEnabled = st.gradeEnabled;
    outSnapshot->actorAmbientEnabled = st.actorAmbientEnabled;
    outSnapshot->contactShadowsEnabled = st.contactShadowsEnabled;
    outSnapshot->timeSeconds = st.timeSeconds;
    outSnapshot->durationSeconds = st.durationSeconds;
    outSnapshot->shadowSize = st.shadowSize;
    outSnapshot->offsetX = st.offsetX;
    outSnapshot->offsetY = st.offsetY;
    outSnapshot->offsetZ = st.offsetZ;
    outSnapshot->yawDegrees = st.yawDegrees;
    strncpy_s(outSnapshot->activeStageId, st.activeStageId.c_str(), _TRUNCATE);
    strncpy_s(outSnapshot->activeAssetKey, st.activeAssetKey.c_str(), _TRUNCATE);
    return true;
}

// Retain the existing public service layout for older clients.
static void PushMotionClockImpl(float, bool) {}

static GakuStageServiceV1 g_service{
    kGakuStageApiVersion,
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

static GakuActorsFreeCameraV1 FindFreeCamera(const GakuHostApi& host) {
    GakuActorsFreeCameraV1 camera{};
    if (!host.queryService ||
        host.queryService(host.hostContext, GAKU_SERVICE_ACTORS_FREE_CAMERA, 1, sizeof(camera), &camera) != GAKU_OK ||
        camera.abiVersion != 1 || camera.structSize < sizeof(camera) || !camera.getState || !camera.setEnabled) return {};
    return camera;
}

static const char* SetFreeCamera(const GakuActorsFreeCameraV1& camera, bool enabled) {
    if (!camera.setEnabled) return "当前 GakuActors 版本未提供自由视角入口。";
    switch (camera.setEnabled(camera.context, enabled ? 1u : 0u)) {
    case GAKU_OK: return nullptr;
    case GAKU_E_UNAVAILABLE: return "当前场景的相机组件尚未就绪。";
    case GAKU_E_CONFLICT: return "上一条自由视角指令正在处理。";
    default: return "暂时无法切换自由视角。";
    }
}

static const char* HandleCameraRequest(const std::string& method, const Value* params, std::string& result) {
    auto& st = State();
    std::lock_guard lock(st.mutex);
    const auto camera = FindFreeCamera(st.host);
    GakuActorsFreeCameraStateV1 state{};
    const bool ready = camera.getState && camera.getState(camera.context, &state) == GAKU_OK;
    if (method == "stage.camera.setEnabled") {
        const auto* enabled = params ? params->Find("enabled") : nullptr;
        if (!enabled || !enabled->IsBool()) return "请选择开启或关闭自由视角。";
        st.freeCameraHandoffError = nullptr;
        if (st.freeCameraWaitingForStage) {
            if (!enabled->boolValue) {
                st.freeCameraWaitingForStage = false;
                st.presetCameraSuspended = false;
            }
        } else if (enabled->boolValue && ready && !state.enabled && !state.handoffPending &&
            (st.performanceCamera || st.roarPerformance.StageCameraOutput() || st.motionCameraHandoff.request)) {
            if (state.commandQueued) return "上一条自由视角指令正在处理。";
            if (!state.canEnable) return "当前场景的相机组件尚未就绪。";
            st.freeCameraWaitingForStage = true;
            st.presetCameraSuspended = true;
        } else {
            if (const auto* error = SetFreeCamera(camera, enabled->boolValue)) return error;
            if (enabled->boolValue) st.presetCameraSuspended = true;
            camera.getState(camera.context, &state);
        }
    }
    const char* message = !ready ? "当前 GakuActors 版本未提供自由视角入口。" :
        st.freeCameraWaitingForStage ? "正在等待 Stage 释放相机" :
        st.freeCameraHandoffError ? st.freeCameraHandoffError : state.message;
    result = std::string(R"({"available":)") + (ready ? "true" : "false") +
        R"(,"canEnable":)" + (state.canEnable ? "true" : "false") +
        R"(,"enabled":)" + (state.enabled ? "true" : "false") +
        R"(,"handoffPending":)" + (state.handoffPending || st.freeCameraWaitingForStage ? "true" : "false") +
        R"(,"commandQueued":)" + (state.commandQueued ? "true" : "false") +
        R"(,"message":)" + ExternalPackages::JsonString(message) + "}";
    return nullptr;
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
    if (method == "stage.camera.status" || method == "stage.camera.setEnabled") {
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
            if (!packages.OpenFolder()) failure = "无法打开舞台包目录。";
        } else if (method == "stage.packages.beginImport") {
            if (!packages.BeginImport()) failure = "无法打开文件选择器，或已有导入正在进行。";
        } else if (method == "stage.packages.pollImport") result = packages.PollImport();
        else failure = "未知的舞台包操作。";
    } else if (method == "stage.mountNative") {
        const auto assetKey = params ? params->StringPath("id", "") : std::string{};
        if (!MountNativeStageVersion(assetKey.c_str(), params ? params->StringPath("version", "") : ""))
            failure = "这个舞台或所选演出版本尚未准备。";
    } else if (method == "stage.cache.check" || method == "stage.cache.repair") {
        auto& state = State();
        if (!state.cacheRepair.Start(state.assetsDir, state.pluginsDir, method == "stage.cache.repair"))
            failure = "游戏缓存检查已经在运行，或无法启动。";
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
        for (const auto& root : roots) {
            std::error_code error;
            for (std::filesystem::directory_iterator it(root, error), end;
                 !error && it != end; it.increment(error)) {
                auto file = it->path();
                if (!it->is_regular_file(error)) continue;
                if (file.extension() == L".tsv" && file.stem().extension() == L".octo") {
                    file = file.parent_path() / file.stem().stem();
                    if (std::filesystem::is_regular_file(file, error)) continue;
                    error.clear();
                }
                const auto ext = file.extension().wstring();
                if (ext != L".bundle" && ext != L".unity3d") continue;
                const auto id = file.stem().u8string();
                if (!id.starts_with(u8"env_3d_live_")) continue;
                auto dependencies = file;
                dependencies += L".deps";
                if (!std::filesystem::is_regular_file(dependencies, error)) {
                    error.clear();
                    continue;
                }
                if (!ids.insert(id).second) continue;
                if (!first) result += ',';
                first = false;
                result += ExternalPackages::JsonString(std::string(id.begin(), id.end()));
            }
        }
        result += "]}";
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
                st.activeStageId != "env_3d_live_all002-00-noon") ||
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
        } else if (key == "suppressOriginalEnvironment") {
            if (st.mountStatus != GAKU_STAGE_STATUS_LOADED || !st.originalEnvironmentLightingReady)
                failure = "原摄影场景没有可屏蔽的外部光，或场景尚未就绪。";
            else st.suppressOriginalEnvironment = params->BoolPath("value", true);
        } else if (key == "suppressOriginalActorLighting") {
            if (st.mountStatus != GAKU_STAGE_STATUS_LOADED || !st.originalActorLighting.HasTargets())
                failure = "原摄影场景没有可屏蔽的人物外部光，或场景尚未就绪。";
            else st.suppressOriginalActorLighting = params->BoolPath("value", true);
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
            else if (key == "loop") st.roarLoop = params->BoolPath("value", false);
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
        else if (target == "hifActor") {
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
                clock.playing = value->boolValue;
            } else if (operation == "seek" && !clock.follow && std::isfinite(number)) {
                clock.time = std::clamp(number, 0.0, duration - 0.0001);
                clock.changed = true;
            } else failure = "角色动作轨参数无效，或仍在跟随舞台。";
        }
        else if (target == "vocalVersion") {
            const auto* version = params->Find("version");
            if (!version || !version->IsString() || !IsStageVocalVersion(version->AsString("")) ||
                st.mountStatus != GAKU_STAGE_STATUS_LOADED ||
                st.sourceKind != GAKU_STAGE_SOURCE_NATIVE_LIVE ||
                st.roarRunner.step != LiveBundleMountRunner::Step::Active || st.performanceDuration <= 0.f) {
                failure = kVocalSwitchError;
            } else {
                st.requestedVocalVersion = version->AsString("");
                st.pendingVocalActor = 0;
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
        } else if (target == "actorProportion" || target == "stagePupils" || target == "freezePausedHead" ||
                   target == "actorProps" || target == "actorSweat") {
            const auto* enabled = params->Find("enabled");
            const bool slotSpecified = params->Find("slot") != nullptr;
            const int slot = params->IntPath("slot", -1);
            if (!enabled || !enabled->IsBool()) failure = "人物微调开关需要布尔值。";
            else if (slotSpecified && (slot < 0 || slot >= static_cast<int>(nativeActorSlots) ||
                                       !st.roarPerformance.ActorSlotReady(static_cast<size_t>(slot))))
                failure = "当前舞台没有此预设角色槽。";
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
                        st.requestedVocalVersion.reset();
                        st.cachedVocal.Cancel();
                        st.pendingVocal.reset();
                    }
                }
                if (!failure) {
                    st.performanceCast = nextCast;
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
            if (st.roarPlaying || st.timeSeconds > 0.001001f || !(testDelta >= 0 && testDelta <= 0.034f) ||
                (skip && testDelta > 0) || !st.roarPerformance.ArmFirstEvaluation(id, skip, testDelta))
                failure = "首次求值诊断需要在第零秒附近暂停。双轮隔离仅用于尚未绑定的 Actors 人物。";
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
        if (st.roarBundle.empty() || st.durationSeconds <= 0 || st.roarRunner.step != LiveBundleMountRunner::Step::Active || !params) {
            failure = "请先接入带原生时间轴的舞台。";
        } else {
            const auto operation = params->StringPath("operation", "");
            if (operation == "play") {
                const bool requested = params->BoolPath("value", false);
                if (requested && !st.roarPlaying) {
                    if (st.roarEndHeld || st.timeSeconds >= st.durationSeconds) {
                        st.timeSeconds = 0;
                        st.roarActorSeekPending = true;
                    }
                    st.roarEndHeld = false;
                    st.roarSeekPending = true;
                }
                st.roarPlaying = requested;
            } else if (operation == "seek") {
                const auto seconds = params->FloatPath("seconds", -1);
                if (std::isfinite(seconds) && seconds >= 0) {
                    const auto maximum = HoldLiveEnding(st) && !st.roarLoop
                        ? LastLiveFrame(st.durationSeconds) : st.durationSeconds;
                    const auto targetTime = std::min(seconds, maximum);
                    st.roarEndHeld = false;
                    st.roarActorSeekPending |= st.timeSeconds != targetTime;
                    st.timeSeconds = targetTime;
                    st.roarSeekPending = true;
                }
                else failure = "播放位置无效。";
            } else failure = "未知的舞台时间轴操作。";
        }
    } else if (method == "stage.meni.transport") {
        auto& st = State();
        std::lock_guard lock(st.mutex);
        if (!st.useMeniGeometry || st.mountStatus != GAKU_STAGE_STATUS_LOADED || !params) {
            failure = "请先挂载 Meni 舞台。";
        } else {
            const auto operation = params->StringPath("operation", "");
            if (operation == "play") {
                st.meniPlaying = params->BoolPath("value", false);
                if (st.meniPlaying && st.timeSeconds >= meni::duration) st.timeSeconds = 0.f;
            } else if (operation == "seek") {
                const float seconds = params->FloatPath("seconds", -1.0f);
                if (std::isfinite(seconds) && seconds >= 0.0f) st.timeSeconds = std::min(seconds, meni::duration);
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
                R"(,"stagePupils":)" + (st.performanceStagePupils[slot] ? "true" : "false") +
                R"(,"freezePausedHead":)" + (st.freezePausedHead[slot] ? "true" : "false") +
                R"(,"actorPropsReady":)" + (st.roarPerformance.ActorPropsReady(slot) ? "true" : "false") +
                R"(,"actorPropsEnabled":)" + (st.actorPropsEnabled[slot] ? "true" : "false") +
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
            ",\"downloadPercent\":" + std::to_string(downloadPercent) +
            ",\"checkingOctoCache\":" + (checkingOcto ? "true" : "false") +
            ",\"searchingOctoCache\":" + (cacheScan && cacheScan->searching ? "true" : "false") +
            ",\"octoEntriesScanned\":" + std::to_string(cacheScan ? cacheScan->scanned.load() : 0) +
            ",\"octoDependenciesChecked\":" + std::to_string(cacheScan ? cacheScan->checked.load() : 0) +
            ",\"mountOctoRepair\":" + mountRepair +
            ",\"sourceKind\":" + std::to_string(snapshot.sourceKind) +
            ",\"activeStageId\":" + ExternalPackages::JsonString(snapshot.activeStageId) +
            ",\"meni\":" + (st.useMeniGeometry ? "true" : "false") +
            ",\"ownsPhotographyBackground\":" + (st.ownsPhotographyBackground.load() ? "true" : "false") +
            ",\"waitingForMotionBackground\":" + (st.motionHandoffStarted ? "true" : "false") +
            ",\"playing\":" + (st.meniPlaying || st.roarPlaying ? "true" : "false") +
            ",\"finalFrameHeld\":" + (st.roarEndHeld ? "true" : "false") +
            ",\"nativeTimeline\":" + (snapshot.sourceKind == GAKU_STAGE_SOURCE_NATIVE_LIVE && snapshot.durationSeconds > 0 ? "true" : "false") +
            ",\"photographyLightingReady\":" + ((st.stageLightingReady || st.roarLightingReady) ? "true" : "false") +
            ",\"pluginVersion\":" + ExternalPackages::JsonString(kPluginVersion) +
            ",\"preservePhotography\":" + (st.preservePhotography ? "true" : "false") +
            ",\"muteSceneBgm\":" + (st.muteSceneBgm ? "true" : "false") +
            ",\"sceneBgmTakenOver\":" + (st.sceneBgm.TakenOverFromOther() ? "true" : "false") +
            ",\"originalEnvironmentLightingReady\":" + (st.originalEnvironmentLightingReady ? "true" : "false") +
            ",\"originalEnvironmentLightComponents\":" + std::to_string(st.originalEnvironmentLighting.ComponentCount()) +
            ",\"originalEnvironmentLightsStillEnabled\":" + std::to_string(st.originalEnvironmentLighting.EnabledAfterIsolation()) +
            ",\"suppressOriginalEnvironment\":" + (st.suppressOriginalEnvironment ? "true" : "false") +
            ",\"suppressOriginalActorLighting\":" + (st.suppressOriginalActorLighting ? "true" : "false") +
            ",\"originalActorLightingReady\":" + (st.originalActorLighting.HasTargets() ? "true" : "false") +
            ",\"originalActorLightVolumes\":" + std::to_string(st.originalActorLighting.ComponentCount()) +
            ",\"originalActorLightVolumesStillEnabled\":" + std::to_string(st.originalActorLighting.EnabledAfterIsolation()) +
            ",\"audioReady\":" + (st.roarAudio.Ready() ? "true" : "false") +
            ",\"audioNative\":" + (st.roarAudio.Native() ? "true" : "false") +
            ",\"audioRunning\":" + (st.roarAudio.Running() ? "true" : "false") +
            ",\"audioTime\":" + std::to_string(st.roarAudio.Ready() ? st.audioStatusPosition : 0.0) +
            R"(,"venueAudio":)" + (st.performanceProfile.BoolPath("venueAudio", false) ? "true" : "false") +
            ",\"muted\":" + (st.roarMuted ? "true" : "false") +
            ",\"loop\":" + (st.roarLoop ? "true" : "false") +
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
            R"(,"sceneFaceOwnership":)" + st.roarPerformance.SceneFaceOwnershipStatus() +
            R"(,"actorLiveFaceWeights":)" + std::to_string(st.roarPerformance.LiveFaceWeightCount()) +
            R"(,"actorFaceOptions":)" + FaceOptionsJson(st.roarPerformance) +
            R"(,"performanceVersion":)" + ExternalPackages::JsonString(st.performanceAudioVersion) +
            R"(,"performanceSinger":)" + ExternalPackages::JsonString(st.performanceSinger) +
            R"(,"vocalSwitchPending":)" + ((st.requestedVocalVersion || st.pendingVocal) ? "true" : "false") +
            R"(,"cameraHeightPoseSamples":)" + st.roarPerformance.CameraHeightPoseSamples() +
            R"(,"actorProportion":)" + st.roarPerformance.ActorProportionStatus() +
            R"(,"actorFineTuning":)" + actorFineTuning +
            R"(,"nativeCameraHeightEnabled":)" + (st.roarPerformance.NativeCameraHeightEnabled() ? "true" : "false") +
            R"(,"autoVocalActor":)" + (st.autoVocalActor ? "true" : "false") +
            R"(,"hideUnboundActors":)" + (st.hideUnboundActors ? "true" : "false") +
            R"(,"motionActorVisibility":)" + (st.motionActorVisibility ? "true" : "false") +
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
                ExternalPackages::JsonString(st.roarPerformance.ActorPhysicsHandoffStatus(1)) + "]" +
            R"(,"actorMotionBridge":[)" + ExternalPackages::JsonString(st.roarPerformance.ActorMotionBridgeStatus(0)) + "," +
                ExternalPackages::JsonString(st.roarPerformance.ActorMotionBridgeStatus(1)) + "]" +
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
            R"(,"actorPresetReady":)" + (st.roarPerformance.ActorReady() ? "true" : "false") +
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
            R"(,"presetCameraShot":)" + std::to_string(st.roarPerformance.CameraShot()) +
            R"(,"presetFocusConfirmed":)" + (st.roarPerformance.FocusConfirmed() ? "true" : "false") +
            R"(,"presetVolumeFocusConfirmed":)" + (st.roarPerformance.VolumeFocusConfirmed() ? "true" : "false") +
            R"(,"monitorTextureReady":)" + (st.roarPerformance.MonitorTextureReady() ? "true" : "false") +
            R"(,"monitorVideoCount":)" + std::to_string(st.roarTimeline.MonitorVideoCount()) +
            R"(,"monitorNativePlaying":)" + (st.roarTimeline.MonitorPlaying() ? "true" : "false") +
            R"(,"monitorVideoFrame":)" + std::to_string(st.monitorStatusFrame) +
            R"(,"hiddenUnboundActorRenderers":)" + std::to_string(st.roarPerformance.HiddenActorRendererCount()) +
            R"(,"stageActorRenderers":)" + std::to_string(st.roarPerformance.CasterRenderers()) +
            R"(,"stageActorCasters":)" + std::to_string(st.roarPerformance.CasterEnabledCount()) +
            R"(,"stageActorRendererLayers":)" + std::to_string(st.roarPerformance.CasterLayers()) +
            R"(,"directionalLightStatus":)" + ExternalPackages::JsonString(st.roarPerformance.Directional().State()) +
            R"(,"actorLightAnchorsReady":)" + std::to_string(st.roarPerformance.ActorLightAnchorsReady()) +
            R"(,"actorLightAnchorsFollowing":)" + std::to_string(st.roarPerformance.ActorLightAnchorsFollowing()) +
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
            R"(,"backgroundPlaneDistance":)" + std::to_string(st.roarPerformance.BackgroundPlaneDistance()) +
            R"(,"nativeSceneSkyStatus":)" + ExternalPackages::JsonString(st.stageSky.SkyStatus()) +
            R"(,"nativeSceneSkySource":)" + ExternalPackages::JsonString(st.stageSky.SkySource()) +
            R"(,"nativeSceneSkyActive":)" + (st.stageSky.NativeSkyActive() ? "true" : "false") +
            R"(,"nativeLightProbeStatus":")" + st.stageProbes.Status() + "\"" +
            R"(,"activeLightProbeCount":)" + std::to_string(st.stageProbes.Count()) +
            R"(,"blackSceneSkyActive":)" + (st.stageSky.Active() ? "true" : "false") +
            R"(,"backgroundViewport":)" + backgroundViewport +
            R"(,"backgroundMovieStatus":)" + ExternalPackages::JsonString(movies.Status()) +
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
    } else if constexpr (operation == SwingProbeOperation::Start) {
        const bool armed = st.roarPerformance.ArmSwingProbe(params.IntPath("actor", 0),
            params.FloatPath("from", -1), params.FloatPath("to", -1), params.IntPath("maxFrames", 240), st.pluginsDir, params.BoolPath("neutralSceneForces", false));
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
        R"({"type":"object","properties":{"actor":{"type":"integer"},"offset":{"type":"integer","minimum":0},"limit":{"type":"integer","minimum":0,"maximum":128}},"additionalProperties":false})",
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
            "stage.swing_probe_start", "Observe one bound actor's native Swing solver over a bounded stage time window.",
            R"({"type":"object","properties":{"actor":{"type":"integer"},"from":{"type":"number","minimum":0},"to":{"type":"number"},"maxFrames":{"type":"integer","minimum":1,"maximum":360},"neutralSceneForces":{"type":"boolean"}},"required":["actor","from","to"],"additionalProperties":false})",
            GAKU_AUTOTOOLS_THREAD_MAIN, 0, InvokeStageSwingProbe<SwingProbeOperation::Start>, nullptr},
        GakuAutoToolsToolDescV1{GAKU_AUTOTOOLS_REGISTRY_VERSION, sizeof(GakuAutoToolsToolDescV1), kPluginId,
            "stage.swing_probe_read", "Read Swing sample counts, status and an optional page of matching solver samples.",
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
        Tool{"stage.external_packages", "stage.packages.list", "List external stage bundles and the selected package.", empty},
        Tool{"stage.mount_meni_geometry", "stage.mountMeniGeometry", "Load the Meni stage geometry in photography.", empty},
        Tool{"stage.mount_native", "stage.mountNative", "Load a prepared internal Live stage by asset ID.",
            R"({"type":"object","properties":{"id":{"type":"string"},"version":{"type":"string"}},"required":["id"],"additionalProperties":false})"},
        Tool{"stage.native_transport", "stage.native.transport", "Play, pause or seek the current Roar stage tracks.",
            R"({"type":"object","properties":{"operation":{"type":"string","enum":["play","seek"]},"value":{"type":"boolean"},"seconds":{"type":"number"}},"required":["operation"],"additionalProperties":false})"},
        Tool{"stage.performance_set", "stage.performance.set", "Assign an existing photography actor or control the preset camera.",
            R"({"type":"object","properties":{"target":{"type":"string","enum":["actor","venueActor","hifActor","virtualActorEffect","camera","cameraZoom","cameraDepth","cameraDepthDeduplicate","cameraBokehBudget","cameraLetterbox","freezePausedHead","stagePupils","placement","actorRigDiagnostic","actorFace","actorInitialResetComparison","actorFirstEvaluation","vocalVersion","autoVocalActor","hideUnboundActors","actorProportion","actorProps","actorDropProp","actorSweat","nativeCameraHeight"]},"slot":{"type":"integer","minimum":0,"maximum":2},"actor":{"type":"integer"},"face":{"type":"string"},"version":{"type":"string"},"operation":{"type":"string","enum":["motion","mark","follow","offset","play","seek"]},"value":{"type":["number","boolean"]},"authored":{"type":"boolean"},"enabled":{"type":"boolean"},"x":{"type":"number"},"y":{"type":"number"},"z":{"type":"number"},"yaw":{"type":"number"},"followLayout":{"type":"boolean"},"reset":{"type":"boolean"},"skip":{"type":"boolean"}},"required":["target"],"additionalProperties":false})"},
        Tool{"stage.render_settings", "stage.console.settings", "Toggle a Stage render option or track for comparison.",
            R"({"type":"object","properties":{"key":{"type":"string","enum":["track","lightingGroup","gobo02Track","actorProps","actorSweat","subtitles","subtitleOverlay","recoverStageCasters","nativeOcclusionTest","campusCartLight"]},"value":{"type":"boolean"},"track":{"type":"integer","minimum":0,"maximum":7}},"required":["key","value"],"additionalProperties":false})"},
        Tool{"stage.cache_check", "stage.cache.check", "Verify the game cache for installed Stage dependencies.", empty},
        Tool{"stage.cache_repair", "stage.cache.repair", "Check and download only missing or invalid Stage game-cache dependencies.", empty},
        Tool{"stage.cache_status", "stage.cache.status", "Read game-cache check and repair results.", empty},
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

static GakuStatus StageActivate(const GakuHostApi* host, void** pluginState) {
    if (!pluginState) return GAKU_E_INVALID_ARGUMENT;
    InitDirectories(g_selfModule);
    if (host) {
        State().host = *host;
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
    const bool ok = st.il2cpp.Resolve();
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
    st.originalEnvironmentScene = 0;
    st.originalPhotographyOwnerScene = 0;
}

static void StageActorTick(void*, void* controller, float) {
    auto& st = State();
    std::unique_lock lock(st.mutex, std::try_to_lock);
    if (!lock.owns_lock() || st.motionOwnsActorPose || !st.roarPerformance.ActorsActive()) return;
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

static bool MotionBackgroundReady(const GakuHostApi& host, int photographyOwner) {
    const auto service = FindStageMotionInput(host);
    GakuStageMotionInput input{};
    return !service.read || (service.read(&input) &&
        (!input.photography || !input.ownerScene || input.ownerScene == photographyOwner));
}

static GakuStageMotionInput ReadMotionPhotography(const GakuHostApi& host, int photographyOwner) {
    const auto service = FindStageMotionInput(host);
    GakuStageMotionInput input{};
    if (service.read && service.read(&input) && input.photography && input.ownerScene == photographyOwner)
        return input;
    return {};
}

static void StageTick(void*, float deltaTime) {
    auto& st = State();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.il2cpp.runtimeThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    const auto now = GetTickCount64();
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
            st.enabled = false;
            st.ownsPhotographyBackground.store(false);
        }
        return;
    }
    if (st.freeCameraWaitingForStage) {
        st.roarPerformance.ReleaseCamera(st.il2cpp);
        // Actors requests its own Motion handoff as it processes the free camera command.
        st.ReleaseMotionCamera();
        st.freeCameraHandoffError = SetFreeCamera(FindFreeCamera(st.host), true);
        st.freeCameraWaitingForStage = false;
    } else if (st.presetCameraSuspended) {
        const auto camera = FindFreeCamera(st.host);
        GakuActorsFreeCameraStateV1 state{};
        // Actors publishes the new state only after completing its queued command.
        if (camera.getState && camera.getState(camera.context, &state) == GAKU_OK &&
            !state.enabled && !state.handoffPending && !state.commandQueued)
            st.presetCameraSuspended = false;
    }
    st.cacheRepair.Tick(st.il2cpp);
    const auto repairMount = [&st](const LiveBundleMountRunner& other, bool start) {
        if (start && !other.repairStarted && !st.cacheRepair.Start(st.assetsDir, st.pluginsDir, true)) return -2;
        return st.cacheRepair.MountProgress();
    };
    auto input = ReadStagePhotography(st.il2cpp, st.runner.mountedSceneHandle,
        st.roarRunner.mountedSceneHandle, st.runner.step == LiveBundleMountRunner::Step::LoadingScene ||
        !st.runner.pendingBundlePath.empty(), st.externalOwnerScene, st.runner.expectedBackground);
    const auto motion = input.photography ? ReadMotionPhotography(st.host, input.ownerScene) : GakuStageMotionInput{};
    st.motionOwnsActorPose = motion.hasMotion &&
        (motion.playing || motion.playbackSeconds > 0.f || motion.trackCamera);
    struct StageMountContext {
        meni::GeometryRuntime& runtime;
        const StagePhotographyInput& input;
        StageRuntimeState& state;
        GakuLogService* log;
    } mountContext{st.meniGeometry, input, st, st.hasLogService ? &st.logService : nullptr};
    const bool opening = !st.runner.pendingBundlePath.empty() && !st.externalOwnerScene;
    bool handoffExpired = false;
    if (opening && input.photography) {
        if (!st.motionHandoffStarted) st.motionHandoffStarted = now;
        const auto elapsed = now - st.motionHandoffStarted;
        // Advertise ownership first so Motion can restore its background on its next tick.
        if (elapsed < 100) return;
        if (!input.backgroundScene || !MotionBackgroundReady(st.host, input.ownerScene)) {
            if (elapsed < 5000) return;
            handoffExpired = true;
        }
    }
    st.motionHandoffStarted = 0;
    const bool samePhotographyOwner = input.photography && st.externalOwnerScene &&
        st.externalOwnerScene == input.ownerScene && st.externalOwnerSession == input.session;
    if (st.requirePhotographyInput && samePhotographyOwner && !input.backgroundScene) {
        if (!st.backgroundMissingSince) st.backgroundMissingSince = now;
        if (now - st.backgroundMissingSince < 400) return;
    }
    st.backgroundMissingSince = 0;
    if (st.requirePhotographyInput || handoffExpired) {
        const bool admitted = input.photography && input.backgroundScene;
        const bool ownerChanged = st.externalOwnerScene &&
            (st.externalOwnerScene != input.ownerScene || st.externalOwnerSession != input.session || st.runner.expectedBackground != input.backgroundScene);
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
            st.mountStatus = leavingPhotography ? GAKU_STAGE_STATUS_LOADING : GAKU_STAGE_STATUS_FAILED;
            st.enabled = false;
            st.activeStageId.clear();
            st.activeAssetKey.clear();
            if (mountContext.log && mountContext.log->write)
                mountContext.log->write(mountContext.log->context, leavingPhotography ? GAKU_LOG_INFO : GAKU_LOG_WARNING,
                    handoffExpired ? "[GakuStage] Motion did not release the photography background; mount cancelled." :
                    leavingPhotography ? "[GakuStage] Photography ended; retiring Stage before native scene loading." :
                    "[GakuStage] Internal stage requires an active photography session.");
        } else {
            st.externalOwnerScene = input.ownerScene;
            st.externalOwnerSession = input.session;
            st.runner.expectedBackground = input.backgroundScene;
            if (st.useMeniGeometry && st.meniPlaying && std::isfinite(deltaTime) && deltaTime > 0.0f) {
                st.timeSeconds = std::min(st.timeSeconds + deltaTime, meni::duration);
                if (st.timeSeconds >= meni::duration) st.meniPlaying = false;
            }
            input.sourceSeconds = st.timeSeconds;
        }
    }
    if (!st.useMeniGeometry || !st.runner.pendingBundlePath.empty() || st.runner.wantUnmount)
        st.meniGeometry.Reset(st.il2cpp);
    const auto prepareStage = [](UnityIl2CppBridge& il, int scene, void* context) {
        auto& mount = *static_cast<StageMountContext*>(context);
        if (mount.state.useMeniGeometry && !mount.runtime.Bind(il, scene, mount.input)) return false;
        mount.state.stageLightingReady = mount.state.stageLighting.Bind(il, scene, mount.state.useMeniGeometry, mount.log);
        mount.state.stageLighting.Apply(il, mount.state.preservePhotography);
        auto& state = mount.state;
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
    auto* log = mountContext.log;
    const bool retiringStage = st.runner.wantUnmount || !st.runner.pendingBundlePath.empty();
    if (retiringStage) {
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
        st.roarAudio.Reset();
        st.roarAudioAttempted = false;
        st.cachedAudio.Cancel();
        st.initialAudioDownload = {};
        st.cachedAudioPending = false;
        st.roarPerformance.Reset(st.il2cpp);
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
    const auto roarAlignment = st.runner.fallbackOffset;
    int32_t status = st.runner.Tick(st.il2cpp, log, +prepareStage, &mountContext,
        [&](bool start) { return repairMount(st.roarRunner, start); });
    st.stageProbes.FinishUnload(st.il2cpp, st.runner);
    if (status != GAKU_STAGE_STATUS_LOADED) {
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
    if (status == GAKU_STAGE_STATUS_LOADED && st.stageLightingReady)
        st.stageLighting.Apply(st.il2cpp, st.preservePhotography);
    if (status == GAKU_STAGE_STATUS_LOADED && !st.runner.wantUnmount) {
        const auto candidateBackground = st.runner.hiddenBackgroundScene ?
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
        }
        if (st.originalBackgroundCollidersReady)
            st.originalBackgroundColliders.Apply(st.il2cpp, st.suppressOriginalColliders);
        if (st.originalEnvironmentLightingReady)
            st.originalEnvironmentLighting.Apply(st.il2cpp, st.suppressOriginalEnvironment, true);
        if (st.originalActorLighting.HasTargets())
            st.originalActorLighting.Apply(st.il2cpp, st.suppressOriginalActorLighting, true);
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
                timelinePath.parent_path() == std::filesystem::path(st.pluginsDir) / L"GakuStage.Assets");
        }
        const unsigned tracks = st.roarTracks & ~(st.preservePhotography ? kPhotographySuppressedTracks : 0u);
        struct RoarMountContext {
            StageRuntimeState& state;
            GakuLogService* log;
            unsigned tracks;
        } context{st, log, tracks};
        const auto bindRoar = [](UnityIl2CppBridge& il, int scene, void* raw) {
            auto& mount = *static_cast<RoarMountContext*>(raw);
            auto& state = mount.state;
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
                muteGobo02OnMount);
            if (state.performanceProfile.IsObject()) {
                const auto dependencies = state.roarRunner.AssetLookupDependencies();
                state.roarPerformance.Bind(il, scene, state.performanceProfile,
                    std::filesystem::path(state.pluginsDir).parent_path().parent_path(),
                    dependencies, &state.performanceError);
                if (state.performanceError && mount.log && mount.log->write)
                    mount.log->write(mount.log->context, GAKU_LOG_WARNING, state.performanceError);
                if (!state.roarPerformance.HifActorReady() && state.venueProfile.IsObject() &&
                    state.performanceProfile.BoolPath("venueEffects", false)) {
                    state.roarPerformance.LoadVenueMarks(state.venueProfile);
                    state.venueMarksActive = true;
                }
                state.roarPerformance.BindVirtualActorShader(il, dependencies);
                state.performanceCamera = state.roarPerformance.CameraReady();
                state.actorPropsEnabled = state.actorSweatEnabled = allActorSlotsEnabled;
                state.subtitlesEnabled = true;
                state.subtitleOverlayEnabled = state.keepSubtitleOverlay;
                state.roarPerformance.BindActorProps(il, state.performanceProfile, dependencies);
                state.roarPerformance.BindActorRigMotions(il, state.performanceProfile, dependencies);
                if (mount.log && mount.log->write) {
                    const auto info = std::string("[GakuStage] Performance preset bindings for ") +
                        state.activeStageId + ": actor=" +
                        (state.roarPerformance.ActorReady() ? "1" : "0") + " camera=" +
                        (state.roarPerformance.CameraReady() ? "1" : "0") + " equipmentReceiver=" +
                        (state.stageEquipment.ReceiverBound() ? "1" : "0") + " equipmentValues=" +
                        std::to_string(state.stageEquipment.BindingCount()) + " actorProps=" +
                        std::to_string(state.roarPerformance.ActorPropsReady());
                    mount.log->write(mount.log->context, GAKU_LOG_INFO, info.c_str());
                }
            }
            return hasStageTracks || state.roarPerformance.ActorReady() || state.roarPerformance.CameraReady();
        };
        status = st.roarRunner.Tick(st.il2cpp, log, bindRoar, &context,
            [&](bool start) { return repairMount(st.runner, start); });
        if (status == GAKU_STAGE_STATUS_LOADED && !st.roarEndHeld) {
            st.runner.ResumeEndParticles(st.il2cpp);
            st.roarRunner.ResumeEndParticles(st.il2cpp);
            st.durationSeconds = st.performanceDuration > 0.f ? st.performanceDuration : static_cast<float>(st.roarTimeline.Duration());
            const bool venueAudio = standaloneVenueEffects && st.performanceProfile.BoolPath("venueAudio", false);
            if (!standaloneActorStage && (!standaloneVenueEffects || venueAudio) && !st.roarAudioAttempted) {
                st.roarAudioAttempted = true;
                const bool native = NativeStageAudio::Open(st.il2cpp, st.pluginsDir, st.activeAssetKey,
                    st.performanceAudioVersion, st.roarAudio, log);
                st.roarSeekPending |= native;
                if (!native) st.initialAudioDownload = NativeStageAudio::Download(
                    st.il2cpp, st.pluginsDir, st.activeAssetKey, st.performanceAudioVersion);
                st.cachedAudioPending = !native && !st.initialAudioDownload && st.cachedAudio.Start(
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
            if (const auto version = std::exchange(st.requestedVocalVersion, std::nullopt)) {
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
            bool seeking = backgroundReady && std::exchange(st.roarSeekPending, false);
            if (!seeking && st.roarPlaying && backgroundReady) {
                if (st.roarAudio.Ready() && st.roarAudio.HasBuffer())
                    st.timeSeconds = std::max(st.timeSeconds, static_cast<float>(st.roarAudio.Position()));
                else if (std::isfinite(deltaTime) && deltaTime > 0)
                    st.timeSeconds += deltaTime;
            }
            const bool holdFinalFrame = backgroundReady && st.durationSeconds > 0 &&
                HoldLiveEnding(st) && !st.roarLoop && st.timeSeconds >= LastLiveFrame(st.durationSeconds);
            if (holdFinalFrame) {
                st.timeSeconds = LastLiveFrame(st.durationSeconds);
                st.roarPlaying = false;
                seeking = true;
                st.roarActorSeekPending = true;
            } else if (backgroundReady && st.timeSeconds >= st.durationSeconds) {
                st.timeSeconds = st.roarLoop && st.roarPlaying ? 0.f : st.durationSeconds;
                st.roarPlaying = st.roarLoop && st.roarPlaying;
                seeking |= st.roarPlaying;
                st.roarActorSeekPending |= st.roarPlaying;
            }
            const double hifDuration = standaloneActorDuration;
            double actorTime = st.performanceDuration > 0
                ? std::min(st.timeSeconds, st.performanceDuration - 0.0001f) : st.timeSeconds;
            bool actorPaused = !st.roarPlaying;
            bool actorSeek = std::exchange(st.roarActorSeekPending, false);
            bool motionReady = true;
            if (standaloneActorStage && st.roarPerformance.HifActorReady()) {
                auto& clock = st.hifActor;
                motionReady = st.roarPerformance.SelectHifMotion(st.il2cpp, clock.motion);
                if (clock.mark != clock.appliedMark) {
                    st.roarPerformance.SelectHifMark(st.performanceProfile.Find("hifActorMarks"), clock.mark);
                    clock.appliedMark = clock.mark;
                }
                const bool changed = std::exchange(clock.changed, false);
                actorPaused = !(clock.follow ? st.roarPlaying : clock.playing);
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
                const auto cast = st.motionOwnsActorPose ? decltype(st.performanceCast){} : st.performanceCast;
                if (st.motionOwnsActorPose) {
                    st.roarPerformance.TickActors(st.il2cpp, input, cast, actorTime,
                        true, actorSeek, actorPaused, st.freezePausedHead, st.performanceStagePupils,
                        st.performancePlacements, st.roarOffset, st.pluginsDir);
                } else if (!motionReady || !st.roarPerformance.TickActors(st.il2cpp, input, cast,
                        actorTime, false, actorSeek, actorPaused, st.freezePausedHead,
                        st.performanceStagePupils,
                        st.performancePlacements, st.roarOffset, st.pluginsDir)) {
                    st.performanceCast = {};
                    st.hifActor.playing = false;
                    st.performanceError = "预设动作绑定或原生求值失败，已交还角色。";
                    if (log && log->write) log->write(log->context, GAKU_LOG_WARNING, st.performanceError);
                }
            }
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
            st.roarPerformance.TickActorVisibility(st.il2cpp,
                input.photography && st.hideUnboundActors && !st.motionActorVisibility);
            const bool actorLightPoseChanged = st.roarPerformance.SyncActorLightAnchors(
                st.il2cpp, input.photography && (tracks & 1u));
            st.roarPerformance.ReleaseFocusBeforeTimeline(st.il2cpp);
            if (backgroundReady && st.roarTimeline.Duration() > 0 &&
                !st.roarTimeline.Seek(st.il2cpp, st.timeSeconds, tracks, st.roarPlaying, seeking, actorLightPoseChanged))
                status = GAKU_STAGE_STATUS_FAILED;
            // Movie decoding has its own clock; actor and camera sampling use the transport.
            double presentationTime = st.timeSeconds;
            if (backgroundReady && movieTrackEnabled && st.roarPlaying && !seeking) {
                const auto nativeTime = st.roarTimeline.LightingDirectorTime(st.il2cpp, 5);
                // The decoder consumes native director time. Use it for both the video
                // gate and the preset shot when the clocks differ by at most one frame.
                if (nativeTime >= 0. && std::abs(nativeTime - st.timeSeconds) <= 1. / 30.)
                    presentationTime = nativeTime;
            }
            if (st.roarAudio.Ready()) {
                st.roarAudio.Volume(st.roarMuted ? 0.f : st.roarVolume);
                if (seeking && status == GAKU_STAGE_STATUS_LOADED) {
                    st.roarAudio.Playing(false);
                    if (!st.roarAudio.Seek(st.timeSeconds)) st.roarAudio.Reset();
                }
                st.roarAudio.SetTimelineTime(st.timeSeconds);
                st.roarAudio.Playing(backgroundReady && status == GAKU_STAGE_STATUS_LOADED && st.roarPlaying);
                // Sample on the game thread while photography is active.
                // The desktop WebView only reads the published value.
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
            st.roarPerformance.TickLighting(st.il2cpp, directionalTime, status == GAKU_STAGE_STATUS_LOADED &&
                input.photography && !st.preservePhotography && (tracks & (1u << 1)) &&
                (st.roarTimeline.AvailableTracks() & (1u << 1)) &&
                (st.lightingGroups & (1u << NativeStageEquipment::Directional)));
            if (st.roarPerformance.LightingProbeRecording())
                st.roarPerformance.TickLightingProbe(st.il2cpp, st.timeSeconds,
                    st.roarTimeline.LightingDirectorTime(st.il2cpp, 0), equipmentTime, st.roarPlaying);
            if (st.roarPerformance.ActorReady() || st.roarPerformance.CameraReady() || st.roarPerformance.StageCameraOutput()) {
                st.roarPerformance.SyncSweatParticles(st.il2cpp,
                    status == GAKU_STAGE_STATUS_LOADED && input.photography);
                st.roarPerformance.TickActorSweat(st.il2cpp, st.host,
                    status == GAKU_STAGE_STATUS_LOADED && input.photography, st.actorSweatEnabled, st.timeSeconds);
                st.roarPerformance.TickStageRenderers(st.il2cpp,
                    input.photography && !st.preservePhotography);
                if (motion.trackCamera && !st.requestMotionCamera && !st.motionCameraHandoff.request)
                    st.performanceCamera = false;
                if (st.requestMotionCamera && st.WantsPresetCamera() && input.photography) {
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
                    st.motionCameraHandoff.isReleased && !st.motionCameraHandoff.isReleased();
                if (waitingForMotion && now >= st.motionCameraDeadline) {
                    st.performanceCamera = false;
                    st.performanceError = "Motion 未能释放相机。请再次点击使用场景预设镜头。";
                }
                if (!st.roarPerformance.TickCamera(st.il2cpp, st.host,
                        st.WantsPresetCamera() && input.photography && !waitingForMotion, st.performanceLiveZoom,
                        st.performanceLiveDepth, st.performanceLetterbox, input.ownerScene,
                        standaloneActorStage ? actorTime : st.timeSeconds,
                        standaloneActorStage ? st.hifActor.motion : -1, st.roarOffset)) {
                    st.performanceCamera = false;
                    const auto* reason = st.roarPerformance.CameraFailure();
                    st.performanceError = reason ? reason : "演出镜头接管或采样失败，已交还摄影相机。";
                    if (log && log->write) log->write(log->context, GAKU_LOG_WARNING, st.performanceError);
                } else if (!input.photography) {
                    st.performanceCamera = false;
                }
                st.roarPerformance.TickActorProps(st.il2cpp,
                    status == GAKU_STAGE_STATUS_LOADED && input.photography,
                    st.actorPropsEnabled,
                    standaloneActorStage ? actorTime + st.hifActor.motion * hifDuration : st.timeSeconds);
            }
            st.nativeOcclusionTestApplied = st.roarPerformance.ApplyNativeOcclusionTest(st.il2cpp,
                st.nativeOcclusionTest && (st.activeStageId == "env_3d_live_hume002-00-noon" ||
                    st.activeStageId == "env_3d_live_all002-00-noon"),
                st.activeStageId == "env_3d_live_hume002-00-noon");
            st.roarPerformance.TickBackground(st.il2cpp,
                input.photography && movieTrackEnabled && backgroundReady, presentationTime,
                st.roarPlaying && backgroundReady, seeking);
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
            const bool cadenceDue = st.roarPlaying && movies.GameTickFps() > 0. &&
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
                SubtitleLineBreaks(original), SubtitleLineBreaks(chinese),
                st.subtitleOriginalStyle, st.subtitleChineseStyle,
                std::filesystem::path(st.assetsDir) / L"gkamsZHFontMIX.otf");
            st.roarPerformance.TickStageShadows(st.il2cpp, input.photography && !st.preservePhotography);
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
            st.roarFailed = true;
            st.venueMarksActive = false;
            st.roarPlaying = false;
            st.roarAudio.Playing(false);
            st.durationSeconds = 0.f;
            st.performanceCast = {};
            st.performanceCamera = false;
            st.roarPerformance.Reset(st.il2cpp);
            st.stageEquipment.Reset(st.il2cpp);
            st.roarRunner.RequestUnmount();
            st.performanceError = "演出预设加载失败。舞台场景仍可用。";
            status = GAKU_STAGE_STATUS_LOADED;
            if (log && log->write) log->write(log->context, GAKU_LOG_WARNING,
                "[GakuStage] Performance timeline failed; unloading companion and retaining the stage scene.");
        }
    }
    if (status == GAKU_STAGE_STATUS_LOADED && !st.runner.wantUnmount) {
        const auto expectedSky = st.sourceKind == GAKU_STAGE_SOURCE_NATIVE_LIVE
            ? NativeStageSky::DedicatedMaterial(st.activeStageId) : std::wstring_view{};
        const bool useNativeProbes = st.sourceKind == GAKU_STAGE_SOURCE_NATIVE_LIVE &&
            st.activeStageId == "env_3d_live_all001-00-noon" &&
            st.suppressOriginalEnvironment && !st.preservePhotography;
        st.stageProbes.Apply(st.il2cpp, useNativeProbes ? st.runner.mountedSceneHandle : 0,
            st.originalEnvironmentScene);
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
    st.sceneBgm.Tick(st.il2cpp, st.muteSceneBgm, log);
    st.ownsPhotographyBackground.store(status > 0 || st.runner.mountedSceneHandle || st.runner.opHandle ||
        st.roarRunner.mountedSceneHandle || st.roarRunner.opHandle);
    if (st.sourceKind != GAKU_STAGE_SOURCE_NONE || st.mountStatus == GAKU_STAGE_STATUS_LOADING) {
        st.mountStatus = static_cast<GakuStageMountStatus>(status);
        st.enabled = status > 0;
    }
}

static void StageShutdown(void*) {
    State().cacheRepair.Wait();
    State().ReleaseMotionCamera();
    State().roarPerformance.ShutdownLightingProbe();
    if (State().il2cpp.ready) {
        State().runner.ReleaseEndParticles(State().il2cpp);
        State().roarRunner.ReleaseEndParticles(State().il2cpp);
        State().sceneBgm.Release(State().il2cpp, nullptr, false);
        State().stageProbes.Shutdown(State().il2cpp);
        State().stageSky.Clear(State().il2cpp);
        RestoreOriginalEnvironment(State());
        State().meniGeometry.Reset(State().il2cpp);
        State().cachedAudio.Cancel();
        State().initialAudioDownload = {};
        State().cachedVocal.Cancel();
        State().pendingVocal.reset();
        State().requestedVocalVersion.reset();
        State().roarAudio.Reset();
        State().roarPerformance.Reset(State().il2cpp);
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


#pragma once

#include "UnityStageRuntime.hpp"
#include "../include/GkJsonLite.hpp"

namespace GakuStage {
class NativeBackgroundMovies {
public:
    // A decoded frame can advance steadily behind the transport. Keep strict
    // admission separate from continuity within an already visible shot.
    static bool FrameStale(int expected, int frame, int& lastDisplayed, bool wrongShot,
                           bool continuous, double fps) {
        if (!continuous) lastDisplayed = -1;
        if (wrongShot) { lastDisplayed = -1; return true; }
        if (frame >= 0) lastDisplayed = frame;
        if (expected < 0 || lastDisplayed < 0) return true;
        const int lag = expected - lastDisplayed;
        // About 1/6 s at 30/60 fps. Never extend the lead allowance.
        const int budget = fps > 0 ? static_cast<int>(std::clamp(fps / 6. + .5, 3., 10.)) : 5;
        return lag > budget || lag < -2;
    }
    struct Player {
        std::string name;
        std::filesystem::path cacheFile;
        double sourceFramesPerSecond{};
        int sourceFrameCount{};
        void *movie{}, *graphic{}, *renderer{};
        void *output{}, *originalMaterial{};
        bool textureBound{};
        bool originallyEnabled{}, visible{}, nativeClipActive{}, fileBound{};
        int frame = -1;
        int decoderStatus = -1;
        bool prepareRequested{}, prepareFailed{}, movieInfoReady{}, prepared{};
        unsigned prepareAttempts{};
        ULONGLONG prepareStarted{};
        int lastDisplayedFrame = -1;
    };

private:
    struct Cue {
        double start, end, clipIn, speed;
        size_t player;
        std::vector<double> cuts;
    };
    struct Visibility {
        const Cue* cue{};
        double cut{};
        bool admitted{};

        bool Update(const Cue* current, bool playing, bool seeking, bool verified,
                    double currentCut = 0., bool stale = false) {
            if (current != cue || currentCut != cut || seeking || !playing || stale) admitted = false;
            cue = current;
            cut = currentCut;
            admitted = cue && (verified || admitted);
            return admitted;
        }
    } visibility;
    struct Cadence {
        ULONGLONG started{}, nextSample{};
        int lastFrame = -1;
        unsigned ticks{}, frames{};
        double gameFps{}, movieFps{};

        void Sample(ULONGLONG now, int frame) {
            if (!nextSample) {
                started = now;
                nextSample = now + 1000;
                lastFrame = frame;
                return;
            }
            ++ticks;
            if (frame >= 0 && frame != lastFrame) {
                ++frames;
                lastFrame = frame;
            }
            if (now < nextSample) return;
            const double elapsed = (now - started) / 1000.;
            gameFps = ticks / elapsed;
            movieFps = frames / elapsed;
            started = now;
            nextSample = now + 1000;
            ticks = frames = 0;
        }
    } cadence;
    std::vector<Player> players;
    std::vector<Cue> cues;
    void *getPlayer{}, *frameAvailable{}, *displayedFrame{}, *nativeDisplayVisible{};
    void *timeToFrame{}, *clampFrame{}, *setAlpha{}, *isClipActive{}, *moviePathField{}, *setPath{};
    void *setFile{}, *stopDecoder{}, *getStatus{}, *setMovieInfo{}, *noneToken{};
    void *invalidateGraphic{}, *getAlpha{}, *getGraphicEnabled{}, *setGraphicEnabled{};
    void *materialCount{};
    void *cloneMaterial{}, *destroyMaterial{}, *movieMaterial{}, *graphicMaterial{}, *assignMaterial{}, *updateMaterial{};
    bool frameDouble{}, enabled{}, wasPlaying{}, nativeTimelineDriver{};
    int selected = -1, expected = -1, staging = -1;
    int drawnPlayer = -1;
    size_t preparedCount{};
    ULONGLONG preparationStarted{};
    bool preparationFailed{};
    bool verified{};
    bool displayAllowed{};
    unsigned lateSamples{}, expiredSamples{};
    const char* status = "unavailable";

    static double Number(const GakuMotion::jsonlite::Value& row, const char* member, double fallback) {
        const auto* field = row.Find(member);
        return field ? field->AsDouble(fallback) : fallback;
    }

    int TimeToFrame(UnityIl2CppBridge& il, void* movie, double seconds) const {
        float secondsFloat = static_cast<float>(seconds);
        void* args[]{frameDouble ? static_cast<void*>(&seconds) : static_cast<void*>(&secondsFloat)};
        return il.ReadValue<int>(timeToFrame, movie, -1, args);
    }

    static int SourceFrame(const Player& player, double local) {
        if (player.sourceFramesPerSecond <= 0 || player.sourceFrameCount <= 0 || !std::isfinite(local)) return -1;
        const double frame = std::floor(local * player.sourceFramesPerSecond + 1e-7);
        return static_cast<int>(std::clamp(frame, 0., static_cast<double>(player.sourceFrameCount - 1)));
    }

    bool PrepareSource(UnityIl2CppBridge& il, const Player& player, void* movie, void* cri) const {
        const auto file = player.cacheFile.u8string();
        const std::string utf8(file.begin(), file.end());
        auto* path = il.stringNew(utf8.c_str());
        auto* token = il.Invoke(noneToken, nullptr);
        int32_t replaceSource = 0;
        void* fileArgs[]{nullptr, path, &replaceSource};
        void* infoArgs[]{token ? il.objectUnbox(token) : nullptr};
        if (!path || !infoArgs[0]) return false;
        if (nativeTimelineDriver) {
            // The current SetMovieInfo establishes the native Timeline movie source.
            return il.InvokeSetter(setMovieInfo, movie, infoArgs);
        }
        return il.ReadValue<bool>(setFile, cri, false, fileArgs) &&
               il.InvokeSetter(setMovieInfo, movie, infoArgs);
    }


public:
    enum class Preparation { Ready, Pending, Failed };

    Preparation PrepareAll(UnityIl2CppBridge& il) {
        if (!enabled) return Preparation::Failed;
        if (preparationFailed) return Preparation::Failed;
        const auto now = GetTickCount64();
        if (!preparationStarted) preparationStarted = now;
        // Finish the native metadata and first-frame lifecycle before starting the graph.
        // Serialize startup so a later player cannot replace a file while another is preparing.
        for (; preparedCount < cues.size(); ++preparedCount) {
            auto& player = players[cues[preparedCount].player];
            if (player.prepared) continue;
            auto* movie = il.gcTarget(player.movie);
            auto* cri = movie ? il.Invoke(getPlayer, movie) : nullptr;
            if (cri) {
                player.decoderStatus = il.ReadValue<int>(getStatus, cri, -1);
                player.movieInfoReady = TimeToFrame(il, movie, 1.) > 0;
                player.frame = il.ReadValue<int>(displayedFrame, cri, -1);
                if (player.movieInfoReady && (nativeTimelineDriver ||
                    (player.decoderStatus == 9 && player.frame == 0))) {
                    player.prepared = true;
                    continue;
                }
                if (player.decoderStatus == 7 && stopDecoder && now - player.prepareStarted >= 750) {
                    il.InvokeSetter(stopDecoder, cri, nullptr);
                    player.prepareStarted = now;
                } else if ((player.decoderStatus == 0 || player.decoderStatus == 6) &&
                    player.prepareAttempts < 2 && (nativeTimelineDriver && !player.prepareRequested ||
                    now - player.prepareStarted >= 750)) {
                    player.prepareRequested = true;
                    ++player.prepareAttempts;
                    player.prepareStarted = now;
                    player.prepareFailed = !PrepareSource(il, player, movie, cri);
                }
            }
            if (now - preparationStarted >= 15000) {
                preparationFailed = true;
                return Preparation::Failed;
            }
            return Preparation::Pending;
        }
        return Preparation::Ready;
    }

    size_t PreparedCount() const {
        return std::count_if(players.begin(), players.end(), [](const Player& player) { return player.prepared; });
    }
    const char* PreparationStatus() const {
        if (!enabled || preparationFailed) return "failed";
        return preparedCount < cues.size() ? "preparing" : "ready";
    }

    const auto& Players() const { return players; }
    bool Staging() const { return staging>=0; }
    void PrimeLayout(UnityIl2CppBridge& il,double target) {
        if (staging<0 || !enabled) return;
        for (const auto& cue:cues) if (int(cue.player)==staging &&
            float(target)>=float(cue.start) && target<cue.end) {
            auto& player=players[staging];
            auto* renderer=il.gcTarget(player.renderer);
            if (!renderer || !player.output) return;
            // The native graph will update the texture before drawing. The
            // canvas callback rechecks admission and can still veto this draw.
            float one=1.f;
            void* args[]{&one};
            il.InvokeSetter(setAlpha,renderer,args);
            if(invalidateGraphic) il.Invoke(invalidateGraphic,il.gcTarget(player.graphic));
            return;
        }
    }
    int Selected() const { return selected; }
    double PreviewTime(unsigned player) const {
        for (const auto& cue:cues) if (cue.player==player)
            return cue.start+std::min(.0001,(cue.end-cue.start)*.5);
        return -1.;
    }
    bool Submitted(UnityIl2CppBridge& il,int player) const {
        return selected==player && player>=0 && verified && displayAllowed &&
            players[player].visible && SubmittedMaterials(il)>0;
    }
    int ExpectedFrame() const { return expected; }
    double ActiveCut() const { return visibility.cue ? visibility.cut : -1.; }
    double GameTickFps() const { return cadence.gameFps; }
    double MovieFrameFps() const { return cadence.movieFps; }
    void* ActiveGraphic(UnityIl2CppBridge& il) const {
        return displayAllowed && selected >= 0 ? il.gcTarget(players[selected].graphic) : nullptr;
    }
    unsigned LateSamples() const { return lateSamples; }
    unsigned ExpiredSamples() const { return expiredSamples; }
    bool DisplayAllowed() const { return displayAllowed; }
    int SubmittedMaterials(UnityIl2CppBridge& il) const {
        if (!displayAllowed || selected<0 || !materialCount) return -1;
        auto* renderer=il.gcTarget(players[selected].renderer);
        return renderer?il.ReadValue<int>(materialCount,renderer,-1):-1;
    }
    bool Enabled() const { return enabled; }
    const char* Status() const { return status; }

    void Clear(UnityIl2CppBridge& il) {
        for (auto& player : players) {
            if (enabled && player.renderer) {
                if (auto* graphic = il.gcTarget(player.graphic)) {
                    if (player.output && il.Invoke(graphicMaterial, graphic) == il.gcTarget(player.output)) {
                        void* args[]{player.originalMaterial ? il.gcTarget(player.originalMaterial) : nullptr};
                        il.InvokeSetter(assignMaterial, graphic, args);
                    }
                    void* restore[]{&player.originallyEnabled};
                    il.InvokeSetter(setGraphicEnabled, graphic, restore);
                }
                float hidden = 0.f;
                void* args[]{&hidden};
                il.InvokeSetter(setAlpha, il.gcTarget(player.renderer), args);
            }
            if (player.output) {
                void* args[]{il.gcTarget(player.output)};
                if (args[0]) il.Invoke(destroyMaterial, nullptr, args);
                il.gcFree(player.output);
            }
            if (player.originalMaterial) il.gcFree(player.originalMaterial);
            for (auto* handle : {player.movie, player.graphic, player.renderer})
                if (handle) il.gcFree(handle);
        }
        staging=-1;
        players.clear();
        cues.clear();
        selected = expected = drawnPlayer = -1;
        verified = enabled = nativeTimelineDriver = false;
        lateSamples = expiredSamples = 0;
        visibility = {};
        cadence = {};
        wasPlaying = false;
        preparedCount = preparationStarted = 0;
        preparationFailed = false;
        displayAllowed = false;
        status = "unavailable";
    }

    bool Bind(UnityIl2CppBridge& il, void* owner, const GakuMotion::jsonlite::Value& profile,
              const std::filesystem::path& gameRoot) {
        Clear(il);
        const auto* sources = profile.Find("nativeScreenSources");
        if (!sources || !sources->IsArray() || !sources->Size() || sources->Size() > 64)
            return false;
        status = "movie_api_unavailable";
        auto* movieClass = il.FindClass("Campus.Timeline", "CampusTimelineCriVideoPlayer");
        auto* rawClass = il.FindClass("UnityEngine.UI", "RawImage");
        auto* container = il.FindClass("CriWare", "CriManaMovieControllerForUI");
        auto* controller = il.FindClass("CriWare", "CriManaMovieMaterialBase");
        auto* cri = il.FindClass("CriWare.CriMana", "Player");
        auto* material = il.FindClass("CriWare", "CriManaMovieMaterial");
        auto* rendererClass = il.FindClass("UnityEngine", "CanvasRenderer");
        auto* cancellationToken = il.FindClass("System.Threading", "CancellationToken");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        if (!movieClass || !rawClass || !container || !controller || !cri || !material || !rendererClass ||
            !cancellationToken || !go || !module || !owner)
            return false;
        const auto field = reinterpret_cast<void*(*)(void*, const char*)>(
            GetProcAddress(module, "il2cpp_class_get_field_from_name"));
        const auto read = reinterpret_cast<void*(*)(void*, void*)>(
            GetProcAddress(module, "il2cpp_field_get_value_object"));
        const auto getClass = reinterpret_cast<void*(*)(void*)>(
            GetProcAddress(module, "il2cpp_object_get_class"));
        auto writeObject = reinterpret_cast<void(*)(void*, void*, void*)>(
            GetProcAddress(module, "il2cpp_field_set_value_object"));
        if (!field || !read || !getClass || !writeObject) return false;
        auto* nameField = field(movieClass, "movieName");
        auto* targetField = field(container, "target");
        moviePathField = field(movieClass, "_moviePath");
        const auto fieldType = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_field_get_type"));
        const auto typeCode = reinterpret_cast<int(*)(void*)>(GetProcAddress(module, "il2cpp_type_get_type"));
        auto* pathType = moviePathField && fieldType ? fieldType(moviePathField) : nullptr;
        if (!pathType || !typeCode || typeCode(pathType) != 0x0e) {
            status = "movie_path_type_mismatch";
            return false;
        }
        setPath = il.FindMethodWithParams(material, "set_moviePath", 1, "String");
        auto* descendants = il.FindMethodWithParams(go, "GetComponentsInChildren", 2, "System.Type", "Boolean");
        getPlayer = il.classGetMethod(controller, "get_player", 0);
        setFile = il.FindMethodWithParams(cri, "SetFile", 3, "CriFsBinder", "String");
        stopDecoder = il.classGetMethod(cri, "Stop", 0);
        getStatus = il.classGetMethod(cri, "get_status", 0);
        setMovieInfo = il.FindMethodWithParams(movieClass, "SetMovieInfo", 1, "CancellationToken");
        noneToken = il.classGetMethod(cancellationToken, "get_None", 0);
        frameAvailable = il.classGetMethod(cri, "get_isFrameAvailable", 0);
        displayedFrame = il.classGetMethod(cri, "GetDisplayedFrameNo", 0);
        nativeDisplayVisible = il.classGetMethod(movieClass, "IsTargetDisplayVisible", 0);
        auto* unityObject = il.FindClass("UnityEngine", "Object");
        cloneMaterial = il.FindMethodWithParams(unityObject, "Instantiate", 1, "UnityEngine.Object");
        destroyMaterial = il.FindMethodWithParams(unityObject, "Destroy", 1, "UnityEngine.Object");
        movieMaterial = il.classGetMethod(controller, "get_material", 0);
        graphicMaterial = il.classGetMethod(rawClass, "get_material", 0);
        assignMaterial = il.classGetMethod(rawClass, "set_material", 1);
        updateMaterial = il.classGetMethod(cri, "UpdateMaterial", 1);
        getGraphicEnabled = il.classGetMethod(rawClass, "get_enabled", 0);
        setGraphicEnabled = il.classGetMethod(rawClass, "set_enabled", 1);
        invalidateGraphic = il.classGetMethod(rawClass, "SetAllDirty", 0);
        materialCount = il.classGetMethod(rendererClass, "get_materialCount", 0);
        auto* getRenderer = il.classGetMethod(rawClass, "get_canvasRenderer", 0);
        setAlpha = il.FindMethodWithParams(rendererClass, "SetAlpha", 1, "Single");
        getAlpha = il.classGetMethod(rendererClass, "GetAlpha", 0);
        auto* keepTransparent = il.classGetMethod(rendererClass, "set_cullTransparentMesh", 1);
        isClipActive = il.classGetMethod(movieClass, "get_IsTimelineClipActive", 0);
        // Current Campus players start their decoder from the native Timeline mixer.
        // Older players expose clip and visibility flags and use Stage's preroll.
        nativeTimelineDriver = !isClipActive && !nativeDisplayVisible &&
            il.classGetMethod(movieClass, "GetSnapshot", 0) &&
            il.classGetMethod(movieClass, "UpdateTimelineFrame", 0);
        timeToFrame = il.FindMethodWithParams(movieClass, "TimeToFrame", 1, "Double");
        frameDouble = timeToFrame != nullptr;
        if (!timeToFrame) timeToFrame = il.FindMethodWithParams(movieClass, "TimeToFrame", 1, "Single");
        clampFrame = il.FindMethodWithParams(movieClass, "ClampFrame", 1, "Int32");
        if (!nameField || !targetField || !descendants || !getPlayer || !setFile || !getStatus ||
            !setMovieInfo || !noneToken || !frameAvailable || !displayedFrame ||
            (!nativeTimelineDriver && (!nativeDisplayVisible || !isClipActive)) ||
            !getGraphicEnabled || !setGraphicEnabled || !getRenderer || !setAlpha || !timeToFrame ||
            !moviePathField || !setPath || !keepTransparent)
            return false;

        for (const auto& source : sources->arrayItems) {
            const auto name = source.StringPath("movieName", "");
            const auto* windows = source.Find("clips");
            if (name.empty() || !windows || !windows->IsArray() || !windows->Size() ||
                std::any_of(players.begin(), players.end(), [&](const Player& p) { return p.name == name; })) {
                Clear(il);
                return false;
            }
            for (const auto& window : windows->arrayItems) {
                const double start = Number(window, "start", NAN);
                const double duration = Number(window, "duration", NAN);
                const double offset = Number(window, "clipIn", NAN);
                const double speed = Number(window, "timeScale", 1.);
                if (!std::isfinite(start + duration + offset + speed) || start < 0 || duration <= 0 ||
                    offset < 0 || speed <= 0 || cues.size() >= 256) { Clear(il); return false; }
                Cue cue{start, start + duration, offset, speed, players.size(), {}};
                if (const auto* markers = source.Find("markers"); markers && markers->IsArray()) {
                    for (const auto& marker : markers->arrayItems) {
                        const auto time = marker.AsDouble(NAN);
                        if (std::isfinite(time) && time > cue.start + 1e-6 && time < cue.end - 1e-6)
                            cue.cuts.push_back(time);
                    }
                    std::sort(cue.cuts.begin(), cue.cuts.end());
                    cue.cuts.erase(std::unique(cue.cuts.begin(), cue.cuts.end()), cue.cuts.end());
                }
                cues.push_back(std::move(cue));
            }
            auto cache = source.StringPath("cachePath", "");
            if (!cache.starts_with("octo/v1/400/") || cache.find("..") != std::string::npos ||
                cache.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/") != std::string::npos) {
                Clear(il);
                status = "movie_cache_path_invalid";
                return false;
            }
            auto file = gameRoot / std::filesystem::path(cache);
            const auto size = Number(source, "cacheSize", -1.);
            const auto verifiedSize = [size](const std::filesystem::path& path) {
                std::error_code error;
                return size >= 1 && static_cast<double>(std::filesystem::file_size(path, error)) == size && !error;
            };
            if (!verifiedSize(file)) {
                const auto movie = source.StringPath("stageMovie", "");
                if (movie == name && movie.ends_with(".usm") &&
                    movie.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") == std::string::npos)
                {
                    const auto plugins = gameRoot / "GakuLoader/plugins";
                    file = plugins / "GakuStage/Assets" / movie;
                    if (!verifiedSize(file)) file = plugins / "GakuStage.Assets" / movie;
                }
            }
            if (!verifiedSize(file)) {
                Clear(il);
                status = "movie_cache_file_missing";
                return false;
            }
            Player player{name, std::move(file)};
            if (const auto* timing = source.Find("frameInfo"); timing && timing->IsObject()) {
                const auto numerator = timing->IntPath("rateNumerator", 0);
                const auto denominator = timing->IntPath("rateDenominator", 0);
                const auto count = timing->IntPath("frameCount", 0);
                const auto fps = denominator > 0 ? double(numerator) / denominator : 0.;
                if (fps >= 1 && fps <= 240 && count > 0) {
                    player.sourceFramesPerSecond = fps;
                    player.sourceFrameCount = count;
                }
            }
            players.push_back(std::move(player));
        }
        std::sort(cues.begin(), cues.end(), [](const Cue& a, const Cue& b) { return a.start < b.start; });
        for (size_t i = 1; i < cues.size(); ++i) {
            if (cues[i].start < cues[i - 1].end - 0.00001) { Clear(il); return false; }
        }

        bool inactive = true;
        void* args[]{il.typeGetObject(il.classGetType(movieClass)), &inactive};
        auto* entries = args[0] ? il.Invoke(descendants, owner, args) : nullptr;
        auto* pin = entries ? il.gcNew(entries, true) : nullptr;
        if (!pin) { Clear(il); status = "movie_hierarchy_unavailable"; return false; }
        auto** objects = reinterpret_cast<void**>(static_cast<char*>(entries) + 32);
        bool unique = true;
        for (uintptr_t i = 0, count = il.arrayLength(entries); i < count; ++i) {
            auto* object = objects[i];
            if (!object || getClass(object) != movieClass) continue;
            const auto name = LiveBundleMountRunner::ReadString(read(nameField, object));
            auto found = std::find_if(players.begin(), players.end(), [&](const Player& candidate) {
                return std::wstring(candidate.name.begin(), candidate.name.end()) == name;
            });
            if (found == players.end()) continue;
            if (found->movie) { unique = false; break; }
            auto* target = read(targetField, object);
            if (target && getClass(target) == rawClass) {
                auto* renderer = il.Invoke(getRenderer, target);
                if (!renderer) continue;
                const auto file = found->cacheFile.u8string();
                const std::string utf8(file.begin(), file.end());
                auto* cached = il.stringNew(utf8.c_str());
                void* pathArgs[]{cached};
                bool cullTransparent = false;
                void* canvasArgs[]{&cullTransparent};
                if (!cached || !il.InvokeSetter(setPath, object, pathArgs) ||
                    !il.InvokeSetter(keepTransparent, renderer, canvasArgs)) continue;
                writeObject(object, moviePathField, cached);
                found->fileBound = read(moviePathField, object) == cached;
                found->movie = il.gcNew(object, false);
                found->originallyEnabled = il.ReadBool(getGraphicEnabled, target);
                found->graphic = il.gcNew(target, false);
                found->renderer = il.gcNew(renderer, false);
            }
        }
        il.gcFree(pin);
        if (!unique || !std::all_of(players.begin(), players.end(),
                                    [](const Player& p) { return p.movie && p.graphic && p.renderer && p.fileBound; })) {
            Clear(il);
            status = "movie_binding_mismatch";
            return false;
        }
        enabled = true;
        Gate(il);
        status = "outside_clip";
        return true;
    }

    void Advance(UnityIl2CppBridge& il, bool visible, bool playing, bool seeking, double seconds) {
        if (!enabled) return;
        const auto cue = visible ? std::find_if(cues.begin(), cues.end(), [=](const Cue& item) {
            return item.start <= seconds && seconds < item.end;
        }) : cues.end();
        // Queue geometry before the first visible frame. Keep alpha zero until
        // the decoder verifies the clip. Never expose an adjacent player's texture.
        staging=-1;
        if (visible && playing && cue==cues.end() && nativeTimelineDriver) {
            for (const auto& upcoming:cues) if (upcoming.start>seconds) {
                if (upcoming.start-seconds<=.15 && players[upcoming.player].output)
                    staging=int(upcoming.player);
                break;
            }
        }
        const auto* currentCue = cue == cues.end() ? nullptr : &*cue;
        double currentCut = currentCue ? currentCue->start : 0.;
        double nextCut = -1.;
        if (currentCue) {
            auto cut = std::upper_bound(currentCue->cuts.begin(), currentCue->cuts.end(), seconds);
            if (cut != currentCue->cuts.begin()) currentCut = *std::prev(cut);
            if (cut != currentCue->cuts.end()) nextCut = *cut;
        }
        if (seeking) drawnPlayer = -1;
        const bool transportChanged = seeking || currentCue != visibility.cue || wasPlaying != playing;
        const auto now = GetTickCount64();
        if (currentCue != visibility.cue || !playing || seeking) cadence = {};
        wasPlaying = playing;
        selected = currentCue ? static_cast<int>(cue->player) : -1;
        if (selected != drawnPlayer) drawnPlayer = -1;
        expected = -1;
        verified = false;
        bool stale = false;
        for (size_t i = 0; i < players.size(); ++i) {
            auto& player = players[i];
            auto* movie = il.gcTarget(player.movie);
            player.nativeClipActive = movie && (nativeTimelineDriver
                ? static_cast<int>(i) == selected
                : il.ReadBool(isClipActive, movie));
            auto* cri = player.nativeClipActive ? il.Invoke(getPlayer, movie) : nullptr;
            player.decoderStatus = cri ? il.ReadValue<int>(getStatus, cri, -1) : -1;
            player.frame = -1;
            if (static_cast<int>(i) != selected || !movie) continue;
            const bool available = cri && il.ReadBool(frameAvailable, cri);
            const int currentFrame = cri && (available || playing)
                ? il.ReadValue<int>(displayedFrame, cri, -1) : -1;
            if (available) player.frame = currentFrame;
            if (playing && !seeking) cadence.Sample(now, currentFrame);
            player.movieInfoReady = TimeToFrame(il, movie, 1.) > 0;
            const double local = cue->clipIn + (seconds - cue->start) * cue->speed;
            expected = player.movieInfoReady ? TimeToFrame(il, movie, local) : -1;
            if (clampFrame && expected >= 0) {
                void* limit[]{&expected};
                expected = il.ReadValue<int>(clampFrame, movie, expected, limit);
            }
            if (expected < 0) expected = SourceFrame(player, local);
            const auto frameAt = [&](double cut) {
                const double position = cue->clipIn + (cut - cue->start) * cue->speed;
                return SourceFrame(player, position);
            };
            const int firstFrame = frameAt(currentCut);
            const int firstNextFrame = nextCut >= 0 ? frameAt(nextCut) : -1;
            const bool wrongShot = player.frame >= 0 &&
                ((firstFrame >= 0 && player.frame < firstFrame) ||
                 (firstNextFrame >= 0 && player.frame >= firstNextFrame));
            verified = player.frame >= 0 && expected >= 0 &&
                !wrongShot && std::abs(player.frame - expected) <= (playing ? 2 : 1);
            const bool continuous = !transportChanged && playing && visibility.admitted &&
                currentCut == visibility.cut;
            const bool expired = FrameStale(expected, player.frame, player.lastDisplayedFrame,
                wrongShot, continuous, player.sourceFramesPerSecond);
            stale = !verified && (wrongShot || (continuous && expired));
            if (continuous && !verified && !expired && player.frame >= 0) ++lateSamples;
            if (continuous && stale && !wrongShot) ++expiredSamples;

        }
        displayAllowed = visibility.Update(currentCue, playing, seeking, verified, currentCut, stale);
        if (!displayAllowed) drawnPlayer = -1;
        status = selected < 0 ? "outside_clip" :
            displayAllowed && !verified ? "holding_display_between_frames" :
            !players[selected].nativeClipActive ? "native_clip_not_active" :
            players[selected].decoderStatus < 0 ? "native_decoder_unavailable" :
            stale ? "stale_frame_hidden" :
            verified ? "frame_verified" : players[selected].prepareFailed ? "source_prepare_failed" :
            expected < 0 ? "movie_info_pending" : "waiting_for_correct_frame";
        Gate(il);
    }

    void Gate(UnityIl2CppBridge& il) {
        if (!enabled) return;
        bool clean = true;
        for (size_t i = 0; i < players.size(); ++i) {
            auto& player = players[i];
            const bool show = static_cast<int>(i) == selected && displayAllowed;
            // A preroll texture can survive an alpha change when the native UI
            // rebuilds its material. Only submit the selected RawImage to Canvas.
            // Keep the object and its CRI controller alive for future seeks.
            auto* graphic = il.gcTarget(player.graphic);
            if (!graphic) { clean = false; player.visible = false; continue; }
            const bool resident=show || staging==int(i);
            if (il.ReadBool(getGraphicEnabled, graphic) != resident) {
                bool draw = resident;
                void* args[]{&draw};
                if (!il.InvokeSetter(setGraphicEnabled, graphic, args) ||
                    il.ReadBool(getGraphicEnabled, graphic) != resident) clean = false;
                if (show) drawnPlayer = -1;
            }
            // Native preroll can overwrite the shared UI material after the
            // selected player has decoded its frame. Isolate only the output.
            if (show && nativeTimelineDriver && updateMaterial && cloneMaterial && destroyMaterial &&
                movieMaterial && graphicMaterial && assignMaterial) {
                auto* movie = il.gcTarget(player.movie);
                auto* cri = il.Invoke(getPlayer, movie);
                auto* current = il.Invoke(graphicMaterial, graphic);
                if (!player.output && cri) {
                    void* source[]{il.Invoke(movieMaterial, movie)};
                    if (!source[0]) source[0] = current;
                    if (auto* mat = source[0] ? il.Invoke(cloneMaterial, nullptr, source) : nullptr) {
                        player.output = il.gcNew(mat, false);
                        if (current) player.originalMaterial = il.gcNew(current, false);
                    }
                }
                void* args[]{player.output ? il.gcTarget(player.output) : nullptr};
                if (cri && args[0] && il.ReadValue<bool>(updateMaterial, cri, false, args)) {
                    player.textureBound = current == args[0] || il.InvokeSetter(assignMaterial, graphic, args);
                    if (current != args[0]) drawnPlayer = -1;
                }
            }
            float opacity = show ? 1.f : 0.f;
            auto* renderer = il.gcTarget(player.renderer);
            if (!getAlpha || il.ReadValue<float>(getAlpha, renderer, -1.f) != opacity) {
                void* args[]{&opacity};
                if (!il.InvokeSetter(setAlpha, renderer, args)) clean = false;
            }
            player.visible = show && (nativeTimelineDriver ||
                il.ReadBool(nativeDisplayVisible, il.gcTarget(player.movie)));
            if (player.visible && drawnPlayer != selected) {
                // Refresh the newly decoded texture without recycling the output camera or its canvas.
                if (invalidateGraphic) il.Invoke(invalidateGraphic, il.gcTarget(player.graphic));
                drawnPlayer = selected;
            }
        }
        if (!clean) {
            verified = false;
            displayAllowed = false;
            visibility.admitted = false;
            status = "display_state_unconfirmed";
        }
    }
};
}

#pragma once
#include "UnityStageRuntime.hpp"
#include "NativeBackgroundMovies.hpp"
#include "../include/GkJsonLite.hpp"

namespace GakuStage {

class NativeBackgroundCanvas {
    struct Cue { double start, end; };
    std::vector<Cue> cues;
    NativeBackgroundMovies movies;
    bool managedClock{};
    void *handle{}, *projection{}, *brainType{};
    void *refreshCanvas{}, *getEnabled{}, *setEnabled{}, *getMode{}, *setMode{}, *getCamera{}, *setCamera{}, *getPlane{};
    void *setProjection{}, *getProjection{}, *brainActive{}, *getComponent{}, *projectionBrain{};
    void *getRectTransform{}, *getRect{}, *transformPoint{}, *worldToViewport{};
    void* (*readObject)(void*, void*){};
    bool ready{}, nativeProjection{}, projectionAttempted{};
    static constexpr int screenSpaceCamera = 1;
    float planeDistance{-1.f};
    std::array<float, 6> viewport{-1.f, -1.f, -1.f, -1.f, -1.f, -1.f};
    ULONGLONG nextMeasurement{};
    const char* status{"unavailable"};

    bool SetVisible(UnityIl2CppBridge& il, void* canvas, bool visible) const {
        if (il.ReadBool(getEnabled, canvas) == visible) return true;
        void* args[]{&visible};
        return il.InvokeSetter(setEnabled, canvas, args) && il.ReadBool(getEnabled, canvas) == visible;
    }

    void MeasureViewport(UnityIl2CppBridge& il, void* camera) {
        auto* graphic = movies.ActiveGraphic(il);
        if (!graphic) {
            viewport.fill(-1.f);
            nextMeasurement = 0;
            return;
        }
        const auto now = GetTickCount64();
        if (now < nextMeasurement || !getRect || !transformPoint || !worldToViewport) return;
        nextMeasurement = now + 250;
        auto* rectTransform = il.Invoke(getRectTransform, graphic);
        if (!rectTransform) return;
        using Vec3 = std::array<float, 3>;
        const auto [x, y, width, height] = il.ReadValue<std::array<float, 4>>(getRect, rectTransform);
        if (width <= 0 || height <= 0) return;
        std::array<float, 6> measured{INFINITY, INFINITY, -INFINITY, -INFINITY, INFINITY, -INFINITY};
        for (auto corner : {Vec3{x,y,0}, Vec3{x+width,y,0}, Vec3{x,y+height,0}, Vec3{x+width,y+height,0}}) {
            void* pointArgs[]{corner.data()};
            auto world = il.ReadValue<Vec3>(transformPoint, rectTransform, {NAN,NAN,NAN}, pointArgs);
            void* worldArgs[]{world.data()};
            const auto [u,v,z] = il.ReadValue<Vec3>(worldToViewport, camera, {NAN,NAN,NAN}, worldArgs);
            if (!std::isfinite(u) || !std::isfinite(v) || !std::isfinite(z)) return;
            measured = {std::min(measured[0], u), std::min(measured[1], v),
                        std::max(measured[2], u), std::max(measured[3], v),
                        std::min(measured[4], z), std::max(measured[5], z)};
        }
        viewport = measured;
    }

    void ReleaseCamera(UnityIl2CppBridge& il, void* canvas) {
        if (projection && nativeProjection) {
            bool off = false;
            void* args[]{&off};
            il.InvokeSetter(setProjection, il.gcTarget(projection), args);
        }
        nativeProjection = projectionAttempted = false;
        if (canvas && il.Invoke(getCamera, canvas)) {
            void* args[]{nullptr};
            il.InvokeSetter(setCamera, canvas, args);
        }
    }

    void BindProjection(UnityIl2CppBridge& il, void* camera) {
        if (projectionAttempted || !projection || !brainType) return;
        projectionAttempted = true;
        auto* value = il.gcTarget(projection);
        if (!value) return;
        auto* owner = il.Invoke(il.mComponentGetGo, camera);
        void* componentArgs[]{il.gcTarget(brainType)};
        auto* brain = owner && componentArgs[0] ? il.Invoke(getComponent, owner, componentArgs) : nullptr;
        if (brain && il.ReadBool(brainActive, brain)) {
            bool on = true;
            void* args[]{&on};
            if (il.InvokeSetter(setProjection, value, args) && readObject(projectionBrain, value) == brain) {
                nativeProjection = true;
                return;
            }
        }
        if (il.ReadBool(getProjection, value)) {
            bool off = false;
            void* args[]{&off};
            il.InvokeSetter(setProjection, value, args);
        }
    }

public:
    bool Bind(UnityIl2CppBridge& il, void* canvas, void* owner, void* canvasClass, void* cameraClass,
              const GakuMotion::jsonlite::Value& profile, const std::filesystem::path& gameRoot) {
        Clear(il);
        const auto* videos = profile.Find("nativeScreenSources");
        status = "clip_manifest_invalid";
        if (!videos || !videos->IsArray() || !cameraClass) return false;
        for (const auto& video : videos->arrayItems) {
            const auto* clips = video.Find("clips");
            if (!clips || !clips->IsArray()) return false;
            for (const auto& clip : clips->arrayItems) {
                const auto* startValue = clip.Find("start");
                const auto* durationValue = clip.Find("duration");
                const double start = startValue ? startValue->AsDouble(NAN) : NAN;
                const double duration = durationValue ? durationValue->AsDouble(NAN) : NAN;
                if (!std::isfinite(start + duration) || start < 0 || duration <= 0) return false;
                cues.push_back({start, start + duration});
                if (cues.size() > 256) return false;
            }
        }
        managedClock = profile.BoolPath("managedBackgroundClock", false);
        refreshCanvas = il.FindMethodWithParams(canvasClass, "UpdateCanvasRectTransform", 1, "Boolean");
        getMode = il.classGetMethod(canvasClass, "get_renderMode", 0);
        getCamera = il.classGetMethod(canvasClass, "get_worldCamera", 0);
        setMode = il.classGetMethod(canvasClass, "set_renderMode", 1);
        setCamera = il.classGetMethod(canvasClass, "set_worldCamera", 1);
        getEnabled = il.classGetMethod(canvasClass, "get_enabled", 0);
        setEnabled = il.classGetMethod(canvasClass, "set_enabled", 1);
        getPlane = il.classGetMethod(canvasClass, "get_planeDistance", 0);
        if (auto* raw = il.FindClass("UnityEngine.UI", "RawImage"))
            getRectTransform = il.classGetMethod(raw, "get_rectTransform", 0);
        if (auto* rect = il.FindClass("UnityEngine", "RectTransform")) {
            getRect = il.classGetMethod(rect, "get_rect", 0);
            if (auto* transform = il.FindClass("UnityEngine", "Transform"))
                transformPoint = il.FindMethodWithParams(transform, "TransformPoint", 1, "Vector3");
        }
        worldToViewport = il.FindMethodWithParams(cameraClass, "WorldToViewportPoint", 1, "Vector3");
        if (cues.empty()) return false;
        status = "canvas_api_unavailable";
        if (!getEnabled || !setEnabled || !getPlane || !getCamera || !setCamera || !getMode || !setMode) return false;
        handle = il.gcNew(canvas, false);
        if (!handle) { status = "canvas_handle_unavailable"; return false; }

        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* projectionClass = il.FindClass("Common.Live", "CampusLiveCanvasProjection");
        auto* brain = il.FindClass("Cinemachine", "CinemachineBrain");
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        if (go && projectionClass && brain && module) {
            const auto field = reinterpret_cast<void*(*)(void*, const char*)>(
                GetProcAddress(module, "il2cpp_class_get_field_from_name"));
            readObject = reinterpret_cast<void*(*)(void*,void*)>(GetProcAddress(module, "il2cpp_field_get_value_object"));
            projectionBrain = field ? field(projectionClass, "_cinemachineBrain") : nullptr;
            getComponent = il.FindMethodWithParams(go, "GetComponent", 1, "System.Type");
            getProjection = il.classGetMethod(projectionClass, "get_enabled", 0);
            setProjection = il.classGetMethod(projectionClass, "set_enabled", 1);
            brainActive = il.classGetMethod(brain, "get_isActiveAndEnabled", 0);
            if (getComponent && getProjection && setProjection && brainActive && projectionBrain && readObject) {
                void* args[]{il.typeGetObject(il.classGetType(projectionClass))};
                auto* value = args[0] ? il.Invoke(getComponent, owner, args) : nullptr;
                auto* type = il.typeGetObject(il.classGetType(brain));
                if (value && type) {
                    projection = il.gcNew(value, false);
                    brainType = il.gcNew(type, false);
                }
            }
        }
        if (managedClock) movies.Bind(il, owner, profile, gameRoot);
        status = "bound";
        return true;
    }

    const NativeBackgroundMovies& Movies() const { return movies; }
    void PrimeLayout(UnityIl2CppBridge& il,double target) {
        if (managedClock) movies.PrimeLayout(il,target);
    }
    NativeBackgroundMovies::Preparation PrepareMovies(UnityIl2CppBridge& il) {
        return managedClock ? movies.PrepareAll(il) : NativeBackgroundMovies::Preparation::Ready;
    }
    void AdvanceMovies(UnityIl2CppBridge& il, bool active, bool playing, bool seeking, double seconds) {
        if (managedClock) movies.Advance(il, active, playing, seeking, seconds);
    }

    void ExpectCanvas() { status = "canvas_not_found"; }
    bool Active() const { return ready; }
    float PlaneDistance() const { return planeDistance; }
    const auto& Viewport() const { return viewport; }
    const char* Status() const { return status; }

    void Apply(UnityIl2CppBridge& il, void* camera, double seconds, bool afterCameraWrite = false) {
        auto* canvas = handle ? il.gcTarget(handle) : nullptr;
        if (!canvas) return;
        ready = false;
        planeDistance = il.ReadValue<float>(getPlane, canvas, -1.f);
        if (!std::isfinite(planeDistance)) planeDistance = -1.f;
        if (!camera) {
            viewport.fill(-1.f);
            SetVisible(il, canvas, false);
            ReleaseCamera(il, canvas);
            status = "disabled";
            return;
        }
        if (!(managedClock && movies.Staging()) && !std::any_of(cues.begin(), cues.end(), [seconds](const Cue& cue) {
            return cue.start <= seconds && seconds < cue.end;
        })) {
            viewport.fill(-1.f);
            SetVisible(il, canvas, false);
            status = "outside_clip";
            return;
        }
        if (il.Invoke(getCamera, canvas) != camera) {
            ReleaseCamera(il, canvas);
            void* args[]{camera};
            if (!il.InvokeSetter(setCamera, canvas, args) || il.Invoke(getCamera, canvas) != camera) {
                SetVisible(il, canvas, false);
                status = "camera_binding_unconfirmed";
                return;
            }
        }
        if (il.ReadValue<int>(getMode, canvas, -1) != screenSpaceCamera) {
            int mode = screenSpaceCamera;
            void* args[]{&mode};
            if (!il.InvokeSetter(setMode, canvas, args) ||
                il.ReadValue<int>(getMode, canvas, -1) != screenSpaceCamera) {
                SetVisible(il, canvas, false);
                status = "canvas_render_mode_unconfirmed";
                return;
            }
        }
        if (managedClock) {
            movies.Gate(il);
            if (!movies.Enabled()) {
                SetVisible(il, canvas, false);
                status = movies.Status();
                return;
            }
        }
        ready = SetVisible(il, canvas, true);
        if (ready) {
            BindProjection(il, camera);
            if (afterCameraWrite && refreshCanvas) {
                bool alignWithCamera = true;
                void* args[]{&alignWithCamera};
                il.InvokeSetter(refreshCanvas, canvas, args);
            }
            if (afterCameraWrite) MeasureViewport(il, camera);
        }
        status = !ready ? "canvas_enable_unconfirmed" :
            managedClock && !movies.DisplayAllowed() ? movies.Status() :
            nativeProjection ? "native_camera_projection" : "authored_camera_canvas";
        if (managedClock && !movies.DisplayAllowed()) ready = false;
    }

    void Clear(UnityIl2CppBridge& il) {
        movies.Clear(il);
        managedClock = false;
        if (handle) {
            if (auto* canvas = il.gcTarget(handle)) {
                SetVisible(il, canvas, false);
                ReleaseCamera(il, canvas);
            }
        }
        for (auto* object : {handle, projection, brainType}) if (object) il.gcFree(object);
        handle = projection = brainType = nullptr;
        cues.clear();
        ready = nativeProjection = projectionAttempted = false;
        planeDistance = -1.f;
        viewport.fill(-1.f);
        nextMeasurement = 0;
        status = "unavailable";
    }
};

}

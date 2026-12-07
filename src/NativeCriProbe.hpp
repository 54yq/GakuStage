#pragma once

#include "UnityStageRuntime.hpp"
#include "ExternalPackages.hpp"
#include <cmath>

namespace GakuStage {

inline std::string InspectNativeCri(UnityIl2CppBridge& il) {
    if (!il.Resolve()) return R"({"available":false})";
    auto* movieClass = il.FindClass("Campus.Timeline", "CampusTimelineCriVideoPlayer");
    auto* materialClass = il.FindClass("CriWare", "CriManaMovieMaterialBase");
    auto* criClass = il.FindClass("CriWare.CriMana", "Player");
    auto* directorClass = il.FindClass("UnityEngine.Playables", "PlayableDirector");
    if (!movieClass || !materialClass || !criClass || !directorClass) return R"({"available":false})";

    const auto quote = [](std::wstring_view value) {
        const auto encoded = std::filesystem::path(value).u8string();
        return ExternalPackages::JsonString(std::string(encoded.begin(), encoded.end()));
    };
    const auto number = [](double value) { return std::to_string(std::isfinite(value) ? value : -1.); };
    const auto lookup = [&](void* type, const char* method) { return il.classGetMethod(type, method, 0); };
    const auto module = GetModuleHandleW(L"GameAssembly.dll");
    const auto field = reinterpret_cast<void*(*)(void*, const char*)>(
        GetProcAddress(module, "il2cpp_class_get_field_from_name"));
    const auto read = reinterpret_cast<void*(*)(void*, void*)>(
        GetProcAddress(module, "il2cpp_field_get_value_object"));
    auto* movieName = field ? field(movieClass, "movieName") : nullptr;
    auto* getPlayer = lookup(materialClass, "get_player");
    auto* active = lookup(movieClass, "get_IsTimelineClipActive");
    auto* visible = lookup(movieClass, "IsTargetDisplayVisible");
    auto* decoderStatus = lookup(criClass, "get_status");
    auto* displayed = lookup(criClass, "GetDisplayedFrameNo");
    auto* decoderTime = lookup(criClass, "GetTime");
    auto* framesAvailable = lookup(criClass, "get_isFrameAvailable");
    auto* isPaused = lookup(criClass, "IsPaused");
    auto* timeToFrame = il.FindMethodWithParams(movieClass, "TimeToFrame", 1, "Double");
    const bool usesDouble = timeToFrame != nullptr;
    if (!timeToFrame) timeToFrame = il.FindMethodWithParams(movieClass, "TimeToFrame", 1, "Single");

    const auto visit = [&](void* klass, const auto& readComponent) {
        bool includeInactive = true;
        void* args[]{il.typeGetObject(il.classGetType(klass)), &includeInactive};
        auto* array = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
        auto* pin = array ? il.gcNew(array, true) : nullptr;
        if (!pin) return;
        auto** items = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
        for (uintptr_t i = 0, count = il.arrayLength(array); i < count; ++i) {
            auto* owner = items[i] ? il.Invoke(il.mComponentGetGo, items[i]) : nullptr;
            if (owner) readComponent(items[i], owner);
        }
        il.gcFree(pin);
    };

    std::string result = R"({"available":true,"movies":[)";
    bool first = true;
    visit(movieClass, [&](void* movie, void* owner) {
        auto* cri = il.Invoke(getPlayer, movie);
        const auto objectName = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, owner));
        const auto name = movieName && read ? LiveBundleMountRunner::ReadString(read(movieName, movie)) : objectName;
        double second = 1.;
        float secondFloat = 1.f;
        void* timeArgs[]{usesDouble ? static_cast<void*>(&second) : static_cast<void*>(&secondFloat)};
        if (!first) result += ',';
        first = false;
        result += R"({"scene":)" + std::to_string(il.ReadSceneHandle(owner)) +
            R"(,"name":)" + quote(name) +
            R"(,"nativeClipActive":)" + (il.ReadBool(active, movie) ? "true" : "false") +
            R"(,"nativeTargetVisible":)" + (il.ReadBool(visible, movie) ? "true" : "false") +
            R"(,"nativeFrameAtOneSecond":)" + std::to_string(il.ReadValue<int>(timeToFrame, movie, -1, timeArgs)) +
            R"(,"decoderStatus":)" + std::to_string(cri ? il.ReadValue<int>(decoderStatus, cri, -1) : -1) +
            R"(,"frameAvailable":)" + (cri && il.ReadBool(framesAvailable, cri) ? "true" : "false") +
            R"(,"decoderPaused":)" + (cri && il.ReadBool(isPaused, cri) ? "true" : "false") +
            R"(,"displayedFrame":)" + std::to_string(cri ? il.ReadValue<int>(displayed, cri, -1) : -1) +
            R"(,"decoderTimeUs":)" + std::to_string(cri ? il.ReadValue<int64_t>(decoderTime, cri, -1) : -1) + "}";
    });
    result += R"(],"directors":[)";
    first = true;
    auto* getTime = lookup(directorClass, "get_time");
    auto* getMode = lookup(directorClass, "get_timeUpdateMode");
    auto* getState = lookup(directorClass, "get_state");
    visit(directorClass, [&](void* director, void* owner) {
        const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, owner));
        if (name != L"MasterTimeline" && name != L"Other" && name != L"PropPresentation" &&
            name != L"Audio" && name != L"Camera") return;
        if (!first) result += ',';
        first = false;
        result += R"({"scene":)" + std::to_string(il.ReadSceneHandle(owner)) + R"(,"name":)" + quote(name) +
            R"(,"time":)" + number(il.ReadValue<double>(getTime, director, -1.)) +
            R"(,"mode":)" + std::to_string(il.ReadValue<int>(getMode, director, -1)) +
            R"(,"state":)" + std::to_string(il.ReadValue<int>(getState, director, -1)) + "}";
    });
    return result + "]}";
}

}

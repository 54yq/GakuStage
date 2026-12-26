#include "../src/RoarTimeline.hpp"
#include <cassert>
#include <cstdio>

// Method-level fake at the Unity bridge boundary. No Unity binary or game
// assets required. Objects outside the additive timeline must remain untouched.
namespace {
using namespace GakuStage;
struct Text {
    char header[16]{};
    int count{};
    wchar_t data[64]{};
    Text(const wchar_t* value) : count(static_cast<int>(wcslen(value))) {
        std::copy_n(value, count, data);
    }
};
struct List {
    char header[24]{};
    uintptr_t count{};
    void* items[24]{};
    void Push(void* value) { items[count++] = value; }
};
struct Node {
    Text name;
    int scene{2}, mode{0}, state{};
    bool enabled{true}, muted{}, texture{};
    List tracks;
};
int pins{};
Node* failed{};
std::map<std::string, List> lists;
std::vector<Node*> stopOrder;
void* Invoke(void* m, void* obj, void** args, void** ex) {
    std::string_view op(static_cast<char*>(m));
    auto* n = static_cast<Node*>(obj);
    if (op == "find") return &lists[static_cast<char*>(args[0])];
    if (op == "go" || op == "get_playableAsset") return obj;
    if (op == "scene") return &n->scene;
    if (op == "name") return &n->name;
    if (op == "get_state") return &n->state;
    if (op == "get_enabled") return &n->enabled;
    if (op == "get_muted") return &n->muted;
    if (op == "get_timeUpdateMode") return &n->mode;
    if (op == "get_targetTexture") return n->texture ? obj : nullptr;
    if (op == "get_rootTrackCount") return &n->tracks.count;
    if (op == "GetRootTrack") return n->tracks.items[*static_cast<int*>(args[0])];
    if (op == "Stop") { stopOrder.push_back(n); n->state = 0; }
    else if (op == "set_enabled") {
        if (n == failed) *ex = n;
        else n->enabled = *static_cast<bool*>(args[0]);
    } else if (op == "set_muted") n->muted = *static_cast<bool*>(args[0]);
    else if (op == "set_timeUpdateMode") n->mode = *static_cast<int*>(args[0]);
    else assert(false);
    return nullptr;
}
void Bridge(UnityIl2CppBridge& il) {
    il.domainGet = []() -> void* {return &lists;};
    il.domainGetAssemblies = [](void*,size_t* count) -> void** {
        static void* assembly = &pins;
        *count = 1;
        return &assembly;
    };
    il.classFromName = [](void*, const char*, const char* s) -> void* {return const_cast<char*>(s);};
    il.classGetMethod = [](void*, const char* s, int) -> void* {return const_cast<char*>(s);};
    il.assemblyGetImage = il.classGetType = il.typeGetObject = il.objectUnbox = il.gcTarget = [](void* p) {return p;};
    il.gcNew = [](void* p, bool) {++pins; return p;};
    il.gcFree = [](void*) {--pins;};
    il.arrayLength = [](void* p) {return static_cast<List*>(p)->count;};
    il.mFindObjectsOfType = const_cast<char*>("find");
    il.mComponentGetGo = const_cast<char*>("go");
    il.mObjectGetName = const_cast<char*>("name");
    il.mGoGetScene = const_cast<char*>("scene");
    il.runtimeInvoke = Invoke;
}
}

int main() {
    UnityIl2CppBridge il;
    Bridge(il);
    Node master{L"MasterTimeline"}, actors{L"Actor"}, camera{L"Camera"}, audio{L"Audio"},
         subtitle{L"Subtitle"}, other{L"Other"}, light{L"Light"}, photo{L"Camera", 1};
    Node actorControl{L"Actor"}, monitorControl{L"Monitor"}, cameraControl{L"Camera"},
         otherControl{L"Other"}, lightControl{L"Light"}, effects{L"Wind"}, props{L"Actor"};
    Node lens{L"lens"}, monitor{L"Monitor"}, photoLens{L"lens", 1}, originalAudio{L"voice"},
         localCamera{L"Camera"}, otherAudio{L"music", 3}, volume{L"Volume"};
    monitor.texture = true;
    cameraControl.muted = true;
    actors.state = master.state = 1;
    for (auto* item : {&actors,&camera,&audio,&subtitle,&other,&master,&light,&photo})
        lists["PlayableDirector"].Push(item);
    for (auto* track : {&actorControl,&monitorControl,&cameraControl,&otherControl,&lightControl})
        master.tracks.Push(track);
    for (auto* track : {&effects,&props}) other.tracks.Push(track);
    for (auto* source : {&originalAudio,&otherAudio}) lists["AudioSource"].Push(source);
    for (auto* item : {&lens,&photoLens}) lists["CinemachineVirtualCamera"].Push(item);
    for (auto* item : {&localCamera,&monitor}) lists["Camera"].Push(item);
    lists["Volume"].Push(&volume);
    GakuMotion::jsonlite::Value profile;
    std::string error;
    assert(GakuMotion::jsonlite::ParseText(R"({"nativeLightingMaster":true})",profile,error));
    NativeTimelineRuntime lease;
    assert(lease.Prepare(il,2,profile,nullptr));
    assert(lease.Owns(2) && !lease.Owns(1));
    assert(stopOrder.size()==2 && stopOrder[0]==&master && stopOrder[1]==&actors);
    assert(master.mode==3 && actors.mode==3 && camera.mode==3 && photo.mode==0);
    assert(!audio.enabled && !subtitle.enabled && other.enabled && actors.enabled);
    assert(actorControl.muted && cameraControl.muted && monitorControl.muted && props.muted);
    assert(!effects.muted && !lightControl.muted && !otherControl.muted);
    assert(!lens.enabled && !localCamera.enabled && photoLens.enabled && monitor.enabled);
    assert(!originalAudio.enabled && otherAudio.enabled && volume.enabled);
    lightControl.muted = true; // a Stage track toggle
    lease.Release(il);
    lease.Release(il);
    assert(pins==0 && !lease.Owns(2));
    assert(master.mode==0 && actors.mode==0 && light.mode==0);
    assert(audio.enabled && subtitle.enabled && lens.enabled && originalAudio.enabled);
    assert(!lightControl.muted && !actorControl.muted && cameraControl.muted && !props.muted);
    failed = &lens;
    assert(!lease.Prepare(il,2,profile,nullptr));
    assert(pins==0 && !lease.Owns(2) && actors.mode==0 && originalAudio.enabled && !props.muted);
    failed = nullptr;
    assert(!lease.Prepare(il,4,profile,nullptr) && pins==0);
    // The scene-ready event and completed asynchronous binder both enter
    // PrepareOriginal. The second callback must preserve the first lease.
    RoarTimeline graph;
    assert(graph.PrepareOriginal(il,2,profile,nullptr,{}));
    const auto held = pins;
    assert(held > 0 && graph.PrepareOriginal(il,2,profile,nullptr,{}) && pins==held);
    graph.Reset(il);
    assert(pins==0 && !actorControl.muted && !props.muted && audio.enabled);
    assert(GakuMotion::jsonlite::ParseText(R"({"timeline":"test-change-stage-performance.bundle"})",profile,error));
    assert(!graph.PrepareOriginal(il,2,profile,nullptr,{}));
    assert(pins==0 && !actorControl.muted && !props.muted && audio.enabled);
    std::puts("original timeline: scene isolation, ownership, stop order, rollback and release OK");
}

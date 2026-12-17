#pragma once
#include <cstdint>

namespace GakuStage {
// The native UiButton reads GetUIActive. Leave the button and the render surface live.
struct StagePhotographyUi {
    int owner{};
    unsigned attempts{};
    uint64_t nextProbe{};

    void Arm() { attempts = 6; nextProbe = 0; }

    template<class Bridge>
    bool Set(Bridge& il, int scene, bool visible) {
        auto* view = il.FindClass("Campus.Photography", "PhotographyPhotoContentView");
        if (!view || !il.mFindObjectsOfType || !il.mComponentGetGo) return false;
        auto* get = il.classGetMethod(view, "GetUIActive", 0);
        auto* set = il.classGetMethod(view, "SetUIVisible", 1);
        if (!get || !set) return false;
        bool inactive = false;
        void* args[]{il.typeGetObject(il.classGetType(view)), &inactive};
        auto* list = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
        auto* pin = list ? il.gcNew(list, true) : nullptr;
        if (!pin) return false;
        auto** items = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
        void* local = nullptr;
        const auto count = il.arrayLength(list);
        for (uintptr_t i = 0; i < count; ++i) {
            auto* go = items[i] ? il.Invoke(il.mComponentGetGo, items[i]) : nullptr;
            if (go && il.ReadSceneHandle(go) == scene) {
                if (local) { local = nullptr; break; }
                local = items[i];
            }
        }
        // Some hosts put the UI in a separate scene. Accept only a unique active view.
        if (!local && count == 1) local = items[0];
        bool done = false;
        if (local) {
            const int active = il.template ReadValue<uint8_t>(get, local, 2);
            if (active == int(visible)) done = true;
            else if (active == int(!visible)) {
                void* value[]{&visible};
                done = il.InvokeSetter(set, local, value);
                if (done && !visible) owner = scene;
            }
        }
        il.gcFree(pin);
        return done;
    }

    template<class Bridge>
    void Loaded(Bridge& il, int scene, uint64_t now) {
        if (!attempts || !scene || now < nextProbe) return;
        --attempts;
        nextProbe = now + 200;
        if (Set(il, scene, false)) attempts = 0;
    }

    template<class Bridge>
    void Release(Bridge& il, int scene) {
        attempts = 0;
        if (owner && owner == scene) Set(il, scene, true);
        owner = 0;
    }
};
}

#pragma once

namespace GakuStage {
// Only hold dedicated scene behaviours; never suspend the actor, animator or face model.
struct StageSceneDriver {
    void* handle{};
    bool original{};
    bool changed{};

    template<class Bridge>
    void Release(Bridge& il, void* alive, void* get, void* set) {
        if (!handle) return;
        auto* component = il.gcTarget(handle);
        void* check[]{component};
        if (changed && original && component && get && set &&
            il.template ReadValue<bool>(alive, nullptr, false, check) &&
            !il.template ReadValue<bool>(get, component, true)) {
            bool on = true;
            void* args[]{&on};
            il.InvokeSetter(set, component, args);
        }
        il.gcFree(handle);
        *this = {};
    }

    template<class Bridge>
    void Hold(Bridge& il, void* target, void* alive, void* get, void* set) {
        if (handle && il.gcTarget(handle) != target) Release(il, alive, get, set);
        if (!target || !get || !set || !alive) return;
        void* check[]{target};
        if (!il.template ReadValue<bool>(alive, nullptr, false, check)) {
            Release(il, alive, get, set);
            return;
        }
        bool enabled = il.template ReadValue<bool>(get, target, false);
        if (!handle) {
            handle = il.gcNew(target, false);
            if (!handle) return;
            original = enabled;
        }
        if (enabled) {
            bool off = false;
            void* args[]{&off};
            if (il.InvokeSetter(set, target, args)) changed = true;
        }
    }
};
}

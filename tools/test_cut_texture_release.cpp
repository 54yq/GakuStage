#include "../src/StageOutputCamera.hpp"
#include <cassert>

namespace {
int loan, texture, releaseMethod, returned, freed;
bool missing;
}

int main() {
    GakuStage::UnityIl2CppBridge il;
    GakuStage::StageOutputCamera camera;
    il.gcTarget = [](void* handle) -> void* {
        assert(handle == &loan);
        return missing ? nullptr : &texture;
    };
    il.runtimeInvoke = [](void* method, void* obj, void** args, void**) -> void* {
        assert(method == &releaseMethod && !obj && args[0] == &texture);
        assert(returned == freed);
        ++returned;
        return nullptr;
    };
    il.gcFree = [](void* handle) {
        assert(handle == &loan && (missing || returned == freed + 1));
        ++freed;
    };
    camera.releaseTemporary = &releaseMethod;
    for (int i = 0; i < 100; ++i) {
        camera.settlingTarget = &loan;
        camera.ReleaseTransient(il);
        camera.ReleaseTransient(il);
        assert(!camera.settlingTarget && returned == i + 1 && freed == returned);
    }
    missing = true;
    camera.settlingTarget = &loan;
    camera.Clear(il);
    assert(!camera.settlingTarget && returned == 100 && freed == 101);
}

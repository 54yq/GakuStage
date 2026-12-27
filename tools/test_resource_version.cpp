#include "../src/StageResourceVersion.hpp"
#include <cassert>
#include <cstring>
#include <iostream>

struct FakeOcto {
    struct Database { int32_t version; int32_t revision; };
    Database* current = nullptr;
    bool ready = false;
    int lookups = 0;
    void* (*objectGetClass)(void*) = [](void* object) { return object; };

    void* FindClass(const char* ns, const char* name) {
        ++lookups;
        assert(!std::strcmp(ns, "Octo") && !std::strcmp(name, "OctoManager"));
        return this;
    }
    const char* classGetMethod(void* type, const char* name, int args) {
        assert(args == 0);
        if (!std::strcmp(name, "get_Version")) assert(type == current);
        else assert(type == this);
        return name;
    }
    bool ReadBool(const char* name, void* owner) {
        assert(!owner && !std::strcmp(name, "get_IsSetupped"));
        return ready;
    }
    void* Invoke(const char* name, void* owner) {
        assert(!owner && ready && !std::strcmp(name, "get_Database"));
        return current;
    }
    template<class T> T ReadValue(const char* name, void* owner) {
        if (!std::strcmp(name, "get_Version")) {
            assert(current && owner == current);
            return current->version;
        }
        assert(!owner && !std::strcmp(name, "get_DbRevision"));
        return current->revision;
    }
};

int main() {
    FakeOcto il;
    FakeOcto::Database first{705100, 113}, second{705200, 1};
    GakuStage::StageResourceVersion value;
    value.Tick(il, 0);
    assert(value.Json() == "null");
    il.ready = true;
    value.Tick(il, 2000);
    assert(value.Json() == "null");
    il.current = &first;
    value.Tick(il, 4000);
    assert(value.Json() == R"({"database":705100,"revision":113})");
    first.revision = 116;
    for (uint64_t now = 4001; now < 9000; ++now) value.Tick(il, now);
    assert(il.lookups == 3);
    value.Tick(il, 9000);
    assert(value.Json() == R"({"database":705100,"revision":116})");
    il.current = &second;
    value.Tick(il, 14000);
    assert(value.Json() == R"({"database":705200,"revision":1})");
    second.revision = 0;
    value.Tick(il, 19000);
    assert(value.Json() == "null");
    il.objectGetClass = nullptr;
    value.Tick(il, 21000);
    assert(value.Json() == "null");
    std::cout << "PASS Octo initialization, refresh, throttle, database replacement and missing data\n";
}

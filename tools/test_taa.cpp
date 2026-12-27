#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/StageTaaSettings.hpp"
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>

namespace {
using Settings = GakuStage::StageTaaSettings;
using Words = std::array<uint32_t, 8>;
constexpr size_t header = 2 * sizeof(void*);
static_assert(header == 16 && sizeof(Words) == 32);

uint32_t bits(float v) {
    uint32_t word;
    std::memcpy(&word, &v, sizeof(word));
    return word;
}

struct Type {
    int code, bytes;
    bool isEnum{};
    Type* base{};
};
struct Field {
    const char* name;
    Type* type;
    size_t offset{};
    int flags{};
};

struct Fixture;
Fixture* active;
struct Fixture {
    Type camera{0x12, 0}, settings{0x11, 32}, integer{0x08, 4}, real{0x0c, 4};
    Type quality{0x11, 4, true, &integer};
    Field outer{"m_TaaSettings", &settings, 128};
    Field fields[8]{
        {"m_Quality", &quality}, {"m_FrameInfluence", &real},
        {"m_JitterScale", &real}, {"m_MipBias", &real},
        {"m_VarianceClampScale", &real}, {"m_ContrastAdaptiveSharpening", &real},
        {"resetHistoryFrames", &integer}, {"jitterFrameCountOffset", &integer}
    };
    Words from{}, to{}, expected{};
    int writes{};
    bool discardWrite{};

    explicit Fixture(bool shuffled = false) {
        active = this;
        const Words source{1, bits(.05f), bits(1.f), bits(0.f), bits(.9f), bits(0.f), 1, 42};
        const Words target{3, bits(.1f), bits(.8f), bits(-.2f), bits(1.1f), bits(.4f), 2, 73};
        // Interleave history with settings to catch a hardcoded 24-byte prefix copy.
        const Words slots{4, 7, 2, 6, 1, 3, 0, 5};
        for (size_t i = 0; i < source.size(); ++i) {
            const size_t slot = shuffled ? slots[i] : i;
            fields[i].offset = header + slot * sizeof(uint32_t);
            from[slot] = source[i];
            to[slot] = target[i];
            expected[slot] = i < 6 ? source[i] : target[i];
        }
    }
};

Settings::Api api{
    [](void* klass, const char* name) -> void* {
        if (klass == &active->camera && !std::strcmp(name, active->outer.name)) return &active->outer;
        if (klass == &active->settings)
            for (auto& f : active->fields) if (!std::strcmp(name, f.name)) return &f;
        return nullptr;
    },
    [](void* object, void* field, void* value) {
        assert(field == &active->outer && (object == &active->from || object == &active->to));
        std::memcpy(value, object, sizeof(Words));
    },
    [](void* object, void* field, void* value) {
        assert(field == &active->outer && object == &active->to);
        ++active->writes;
        if (!active->discardWrite) std::memcpy(object, value, sizeof(Words));
    },
    [](void* field) -> void* { return static_cast<Field*>(field)->type; },
    [](void* type) { return static_cast<Type*>(type)->code; },
    [](void* type) { return type; },
    [](void* type, uint32_t* align) {
        if (align) *align = 4;
        return static_cast<Type*>(type)->bytes;
    },
    [](void* field) { return static_cast<Field*>(field)->offset; },
    [](void* field) { return static_cast<Field*>(field)->flags; },
    [](void* type) { return static_cast<Type*>(type)->isEnum; },
    [](void* type) -> void* { return static_cast<Type*>(type)->base; }
};

void copyAndRepeat(bool shuffled) {
    Fixture f(shuffled);
    Settings settings{};
    const auto source = f.from;
    assert(settings.Status() == "null");
    assert(settings.Copy(api, &f.camera, &f.from, &f.to));
    assert(settings.Status().find(R"("matched":true)") != std::string::npos);
    assert(f.writes == 1 && f.from == source && f.to == f.expected);
    // Different per-camera history alone must never trigger another write.
    assert(settings.Copy(api, &f.camera, &f.from, &f.to));
    assert(f.writes == 1 && f.from == source && f.to == f.expected);
    const auto k = (f.fields[1].offset - header) / sizeof(uint32_t);
    f.from[k] = f.expected[k] = bits(.075f);
    assert(settings.Copy(api, &f.camera, &f.from, &f.to));
    assert(f.writes == 2 && f.to == f.expected);
}

template<class Change>
void reject(Change change) {
    Fixture f;
    Settings settings{};
    auto functions = api;
    change(f, functions);
    const auto source = f.from, target = f.to;
    assert(!settings.Copy(functions, &f.camera, &f.from, &f.to));
    assert(f.writes == 0 && f.from == source && f.to == target);
}
}

int main() {
    copyAndRepeat(false);
    copyAndRepeat(true);
    reject([](auto&, auto& functions) { functions = Settings::Api{}; });
    reject([](auto& f, auto&) { f.outer.flags = 0x10; });
    reject([](auto& f, auto&) { f.fields[3].flags = 0x10; });
    reject([](auto& f, auto&) { f.fields[5].name = "missing"; });
    reject([](auto& f, auto&) { f.fields[1].offset = header - 4; });
    reject([](auto& f, auto&) { f.fields[1].offset = header + 32; });
    reject([](auto& f, auto&) { f.fields[4].offset = f.fields[2].offset; });
    reject([](auto& f, auto&) { f.settings.code = 0x12; });
    reject([](auto& f, auto&) { f.settings.bytes = 36; });
    reject([](auto& f, auto&) { f.fields[4].offset += 1; });
    reject([](auto& f, auto&) { f.from[1] = 0x7fc00000; });
    reject([](auto& f, auto&) { f.from[0] = 5; });
    reject([](auto& f, auto&) { f.fields[2].type = &f.integer; });
    reject([](auto& f, auto&) { f.quality.isEnum = false; });
    reject([](auto& f, auto&) { f.quality.base = &f.real; });

    Fixture f;
    Settings settings{};
    f.discardWrite = true;
    const auto source = f.from, target = f.to;
    assert(!settings.Copy(api, &f.camera, &f.from, &f.to));
    assert(settings.Status().find(R"("matched":false)") != std::string::npos);
    assert(f.writes > 0 && f.from == source && f.to == target);
}

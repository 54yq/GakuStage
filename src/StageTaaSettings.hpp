#pragma once

#include <windows.h>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

namespace GakuStage {

// TemporalAA.Settings is an inline value. Only import serialized controls.
// The last two fields and the history textures belong to the output camera.
class StageTaaSettings {
public:
    struct Api {
        void* (*field)(void*, const char*);
        void (*read)(void*, void*, void*);
        void (*write)(void*, void*, void*);
        void* (*fieldType)(void*);
        int (*typeCode)(void*);
        void* (*fromType)(void*);
        int (*size)(void*, uint32_t*);
        size_t (*offset)(void*);
        int (*flags)(void*);
        bool (*isEnum)(void*);
        void* (*enumBase)(void*);

        static Api Resolve() {
            auto module = GetModuleHandleW(L"GameAssembly.dll");
            if (!module) return {};
            return {
                reinterpret_cast<decltype(field)>(GetProcAddress(module, "il2cpp_class_get_field_from_name")),
                reinterpret_cast<decltype(read)>(GetProcAddress(module, "il2cpp_field_get_value")),
                reinterpret_cast<decltype(write)>(GetProcAddress(module, "il2cpp_field_set_value")),
                reinterpret_cast<decltype(fieldType)>(GetProcAddress(module, "il2cpp_field_get_type")),
                reinterpret_cast<decltype(typeCode)>(GetProcAddress(module, "il2cpp_type_get_type")),
                reinterpret_cast<decltype(fromType)>(GetProcAddress(module, "il2cpp_class_from_type")),
                reinterpret_cast<decltype(size)>(GetProcAddress(module, "il2cpp_class_value_size")),
                reinterpret_cast<decltype(offset)>(GetProcAddress(module, "il2cpp_field_get_offset")),
                reinterpret_cast<decltype(flags)>(GetProcAddress(module, "il2cpp_field_get_flags")),
                reinterpret_cast<decltype(isEnum)>(GetProcAddress(module, "il2cpp_class_is_enum")),
                reinterpret_cast<decltype(enumBase)>(GetProcAddress(module, "il2cpp_class_enum_basetype"))
            };
        }
    };

private:
    using Value = std::array<uint32_t, 8>;
    using Slots = std::array<size_t, 6>;
    std::string status{"null"};

    static bool Layout(const Api& a, void* field, Slots& slots) {
        auto* type = field ? a.fieldType(field) : nullptr;
        if (!type || (a.flags(field) & 0x30) || a.typeCode(type) != 0x11) return false;
        auto* klass = a.fromType(type);
        uint32_t align{};
        if (!klass || a.size(klass, &align) != sizeof(Value)) return false;
        constexpr const char* names[] = {"m_Quality", "m_FrameInfluence", "m_JitterScale",
            "m_MipBias", "m_VarianceClampScale", "m_ContrastAdaptiveSharpening"};
        // Metadata offsets include the boxed object header. field_get_value omits it.
        constexpr size_t header = 2 * sizeof(void*);
        std::array<bool, 8> taken{};
        for (size_t i = 0; i < slots.size(); ++i) {
            auto* member = a.field(klass, names[i]);
            auto* t = member ? a.fieldType(member) : nullptr;
            if (!t || (a.flags(member) & 0x30)) return false;
            if (i == 0) {
                auto* quality = a.typeCode(t) == 0x11 ? a.fromType(t) : nullptr;
                auto* base = quality && a.isEnum(quality) ? a.enumBase(quality) : nullptr;
                if (!base || a.typeCode(base) != 0x08) return false;
            } else if (a.typeCode(t) != 0x0c) return false;
            const size_t offset = a.offset(member);
            if (offset < header || offset >= header + sizeof(Value) || offset % sizeof(uint32_t)) return false;
            const size_t index = (offset - header) / sizeof(uint32_t);
            if (taken[index]) return false;
            taken[index] = true;
            slots[i] = index;
        }
        return true;
    }

    static std::string Describe(const Value& v, const Slots& slots) {
        constexpr const char* names[] = {"quality", "frameInfluence", "jitterScale",
            "mipBias", "varianceClampScale", "contrastAdaptiveSharpening"};
        std::string result = "{";
        for (size_t i = 0; i < slots.size(); ++i) {
            if (i) result += ',';
            result += std::string("\"") + names[i] + "\":";
            if (!i) result += std::to_string(v[slots[i]]);
            else {
                const float x = std::bit_cast<float>(v[slots[i]]);
                result += std::isfinite(x) ? std::to_string(x) : "null";
            }
        }
        return result + "}";
    }

public:
    const std::string& Status() const { return status; }

    bool Copy(const Api& a, void* klass, void* from, void* to) {
        status = R"({"matched":false,"reason":"unavailable"})";
        if (!klass || !from || !to || from == to || !a.field || !a.read || !a.write || !a.fieldType ||
            !a.typeCode || !a.fromType || !a.size || !a.offset || !a.flags || !a.isEnum || !a.enumBase) return false;
        auto* field = a.field(klass, "m_TaaSettings");
        Slots slots{};
        status = R"({"matched":false,"reason":"layout"})";
        if (!Layout(a, field, slots)) return false;
        Value src{}, initial{}, actual{};
        a.read(from, field, src.data());
        a.read(to, field, initial.data());
        Value desired = initial;
        for (size_t i = 0; i < slots.size(); ++i) {
            const auto k = slots[i];
            if (i ? !std::isfinite(std::bit_cast<float>(src[k])) : src[k] > 4) {
                status = R"({"matched":false,"reason":"invalidSource"})";
                return false;
            }
            desired[k] = src[k];
        }
        if (initial != desired) a.write(to, field, desired.data());
        a.read(to, field, actual.data());
        status = std::string(R"({"matched":)") + (actual == desired ? "true" : "false") +
            R"(,"source":)" + Describe(src, slots) + R"(,"initial":)" + Describe(initial, slots) +
            R"(,"output":)" + Describe(actual, slots) + "}";
        return actual == desired;
    }
};

}

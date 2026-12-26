#pragma once
#include <algorithm>
#include <map>
#include <string>
#include <string_view>

namespace GakuStage::RigMask {
enum class Kind { Secondary, Tongue };

inline bool Suppress(Kind kind, std::wstring_view type, std::wstring_view path, std::wstring_view name) {
    if (type != L"UnityEngine.Transform") return false;
    if (kind == Kind::Tongue) {
        constexpr std::wstring_view base=L"/Head_Face/Tongue1";
        const auto start = path.find(base);
        if (start == path.npos ||
            (start+base.size() < path.size() && path[start+base.size()]!=L'/')) return false;
        return path.substr(path.rfind(L'/')+1) == name &&
            (name == L"Tongue1" || name == L"Tongue2" || name == L"Tongue3" || name == L"Tongue4");
    }
    if (!path.ends_with(L"_S")) return false;
    if (path.find(L"/Head_Hair/") != path.npos) return true;
    if (!path.starts_with(L"Root_Body/Reference/")) return false;
    std::wstring lower(name);
    for (auto& ch : lower) if (ch >= L'A' && ch <= L'Z') ch += L'a' - L'A';
    for (const auto* garment : {L"jacket", L"coat", L"skirt", L"sleeve", L"frill",
                                 L"furisode", L"poncho", L"cloth", L"cape"})
        if (lower.find(garment) != lower.npos) return true;
    return false;
}

// Parent paths are required by AvatarMask. Adding a child must not re-enable a
// masked parent. Keep all explicit non-target bindings (including props).
struct Plan {
    std::map<std::wstring, bool> active{{L"", true}};
    bool changed{};
    void Include(Kind kind, std::wstring_view type, std::wstring_view path, std::wstring_view name) {
        if (path.empty()) return;
        const bool drop = Suppress(kind, type, path, name);
        changed |= drop;
        active.try_emplace(std::wstring(path), true).first->second &= !drop;
        for (;;) {
            auto slash = path.rfind(L'/');
            if (slash == path.npos) break;
            path = path.substr(0, slash);
            const auto [entry, added] = active.try_emplace(std::wstring(path), true);
            if (!added) break;
        }
    }
};
}

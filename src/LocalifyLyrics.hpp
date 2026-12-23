#pragma once
#include "../include/GkJsonLite.hpp"
#include <filesystem>
#include <cstring>
#include <string_view>
#include <unordered_map>

// Localify switches immutable package directories through resource-index.json.
// Read only on performance selection. Never touch files from the frame callback.
namespace LocalifyLyrics {
using Dictionary = std::unordered_map<std::string, std::string>;
using GakuMotion::jsonlite::Value;
namespace fs = std::filesystem;

inline std::string Trim(std::string s) {
    std::string_view view(s);
    while (!view.empty()) {
        if (view.starts_with("　")) view.remove_prefix(3);
        else if (view.ends_with("　")) view.remove_suffix(3);
        else if (std::strchr(" \t\r\n", view.front())) view.remove_prefix(1);
        else if (std::strchr(" \t\r\n", view.back())) view.remove_suffix(1);
        else break;
    }
    return std::string(view);
}

inline std::string Clean(std::string s) {
    for (size_t i = 0; (i = s.find('<', i)) != s.npos;) {
        auto end = s.find('>', i);
        if (end == s.npos) return {};
        auto tag = s.substr(i, end - i + 1);
        if (tag == "<br>") i = end + 1;
        else if (tag == "</size>" || tag.starts_with("<size=")) s.erase(i, tag.size());
        else return {};
    }
    return Trim(s);
}

inline std::string Compact(std::string text) {
    for (auto token : {"<br>", "　", " ", "\t", "\r", "\n"}) {
        size_t i = 0;
        while ((i = text.find(token, i)) != text.npos) text.erase(i, std::strlen(token));
    }
    return text;
}

inline std::string Translation(const std::string& key, std::string value) {
    auto original = Compact(Clean(key));
    value = Clean(value);
    if (original.empty()) return {};
    auto split = value.find('\n');
    if (split != value.npos) {
        auto first = Trim(value.substr(0, split));
        auto second = Trim(value.substr(split + 1));
        if (Compact(first) == original) value = second;
        else if ((key.find("<br>") != key.npos || key.find('\n') != key.npos) &&
                 !first.empty() && !second.empty()) {
            // Some entries translate both lines instead of repeating the Japanese.
            value = first + "<br>" + second;
        } else return {};
    }
    auto translated = Compact(value);
    if (translated.empty() || translated == original || value.find_first_of("\r\n") != value.npos) return {};
    return value;
}

inline bool Read(const fs::path& path, Value& data) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec) || fs::file_size(path, ec) > 1024 * 1024) return false;
    auto bytes = path.u8string();
    std::string error;
    return GakuMotion::jsonlite::ParseFile(std::string(bytes.begin(), bytes.end()), data, error)
        && data.IsObject();
}

struct Catalog {
    std::string pack;
    std::unordered_map<std::string, Dictionary> songs;
    Dictionary shared;

    void Load(const fs::path& root) {
        Value index;
        if (!Read(root / "resource-index.json", index) ||
            index.StringPath("activeTranslation.source", "") != "managed") {
            *this = {};
            return;
        }
        auto id = index.StringPath("activeTranslation.id", "");
        if (!id.starts_with("translation-") || id.size() > 128 ||
            id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != id.npos) {
            *this = {};
            return;
        }
        if (id == pack) return;
        *this = {};
        auto dir = root / "packs" / id / "local-files/genericTrans/genericTrans/lyrics";
        std::error_code ec;
        bool complete = true;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            auto path = it->path();
            auto stem = path.stem().u8string();
            std::string name(stem.begin(), stem.end());
            if (path.extension() != ".json" || !(name.starts_with("srt_live_") || name.starts_with("srt_lvie_"))) continue;
            Value lines;
            if (!Read(path, lines)) { complete = false; continue; }
            auto& song = songs[name.substr(9)];
            for (const auto& [raw, entry] : lines.objectMembers) {
                if (!entry.IsString()) continue;
                auto key = Trim(raw);
                auto text = Translation(key, entry.stringValue);
                if (text.empty()) continue;
                // Empty marks ambiguous text, regardless of file enumeration order.
                for (auto* dict : {&song, &shared}) {
                    auto [pos, inserted] = dict->try_emplace(key, text);
                    if (!inserted && pos->second != text) pos->second.clear();
                }
            }
        }
        if (!ec && complete && !songs.empty()) pack = id;
    }

    Dictionary Select(const std::string& timeline) const {
        Dictionary result = shared;
        const std::string suffix = "-stage-performance.bundle";
        if (timeline.starts_with("tln_live_") && timeline.ends_with(suffix)) {
            auto song = timeline.substr(9, timeline.size() - 9 - suffix.size());
            if (auto it = songs.find(song); it != songs.end()) {
                for (const auto& [key, value] : it->second) result[key] = value;
            }
        }
        return result;
    }
};
}

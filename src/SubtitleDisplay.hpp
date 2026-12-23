#pragma once
#include <string>
#include <string_view>

namespace GakuStage {
// Only for presentation. Translation dictionaries use the original markup as keys.
inline std::string SubtitleDisplayText(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    bool separator = false;
    while (!raw.empty()) {
        if (raw.starts_with("<br>") || raw.front() == '\r' || raw.front() == '\n') {
            raw.remove_prefix(raw.front() == '<' ? 4 : 1);
            separator = true;
            continue;
        }
        if (raw.starts_with("</size>")) {
            raw.remove_prefix(7);
            continue;
        }
        if (raw.starts_with("<size=")) {
            const auto end = raw.find_first_not_of("0123456789.", 6);
            if (end != raw.npos && end > 6 && raw[end] == '>') {
                raw.remove_prefix(end + 1);
                continue;
            }
        }
        if (separator && !out.empty() && out.back() != ' ' && raw.front() != ' ')
            out += ' ';
        separator = false;
        out += raw.front();
        raw.remove_prefix(1);
    }
    return out;
}
}

#include "../src/LocalifyLyrics.hpp"
#include "../src/SubtitleDisplay.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace LocalifyLyrics;

int main(int argc, char** argv) {
    assert(Translation("歌", "歌\r\n中文\r\n") == "中文");
    assert(Translation("歌<br>詞", "<size=37>歌　詞\n歌词</size>") == "歌词");
    assert(Trim(" 歌　\r\n") == "歌");
    assert(Translation("歌<br>詞", "歌曲　\n文字") == "歌曲<br>文字");
    assert(Translation("歌", "译文") == "译文");
    assert(Translation("歌", "不同\n译文").empty());
    assert(Translation("歌", "歌\n歌").empty());
    assert(Translation("歌", "<color=red>译文").empty());
    Catalog c;
    if (argc == 3) {
        c.Load(argv[1]);
        assert(!c.pack.empty());
        Value cues;
        assert(Read(argv[2], cues));
        for (const auto& [id, entry] : cues.objectMembers) {
            auto dict = c.Select(entry.arrayItems.at(0).stringValue);
            size_t row = 0;
            for (auto& line : entry.arrayItems.at(1).arrayItems) {
                auto& translated = dict[Trim(line.stringValue)];
                for (const auto& raw : {line.stringValue, translated}) {
                    auto text = GakuStage::SubtitleDisplayText(raw);
                    assert(text.find_first_of("\r\n") == std::string::npos);
                    assert(text.find("<br>") == std::string::npos);
                    assert(text.find("<size=") == std::string::npos);
                    assert(text.find("</size>") == std::string::npos);
                }
                std::cout << id << '\t' << row++ << '\t' << translated << '\n';
            }
        }
        return 0;
    }
    auto root = fs::temp_directory_path() / ("stage-lyrics-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(root));
    auto select = [&](std::string id) {
        std::ofstream(root / "resource-index.json") << R"({"activeTranslation":{"source":"managed","id":")" << id << R"("}})";
        c.Load(root);
    };
    auto dir = root / "packs/translation-1/local-files/genericTrans/genericTrans/lyrics";
    fs::create_directories(dir);
    std::ofstream(dir / "srt_live_a.json") << R"({"歌":"甲","共":"通"})";
    std::ofstream(dir / "srt_live_b.json") << R"({"歌":"乙"})";
    std::ofstream(dir / "home_voice_subtitles.json") << R"({"共":"错"})";
    select("translation-1");
    assert(c.Select("tln_live_a-stage-performance.bundle")["歌"] == "甲");
    assert(c.Select("tln_live_b-stage-performance.bundle")["歌"] == "乙");
    assert(c.shared.at("歌").empty() && c.shared.at("共") == "通");
    select("translation-../bad");
    assert(c.shared.empty());
    select("translation-2");
    assert(c.shared.empty());
    auto next = root / "packs/translation-2/local-files/genericTrans/genericTrans/lyrics";
    fs::create_directories(next);
    std::ofstream(next / "srt_live_a.json") << "{";
    select("translation-2");
    assert(c.pack.empty());
    std::ofstream(next / "srt_live_a.json") << R"({"歌":"新"})";
    select("translation-2");
    assert(c.shared.at("歌") == "新");
    fs::remove_all(root);
}

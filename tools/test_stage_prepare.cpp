#include "../src/GakuStagePlugin.cpp"
#include <iostream>

using GakuMotion::jsonlite::Value;

static bool equivalent(const Value& a, const Value& b) {
    if (a.type != b.type || a.boolValue != b.boolValue || a.numberValue != b.numberValue ||
        a.stringValue != b.stringValue || a.arrayItems.size() != b.arrayItems.size() ||
        a.objectMembers.size() != b.objectMembers.size()) return false;
    for (size_t i = 0; i < a.arrayItems.size(); ++i)
        if (!equivalent(a.arrayItems[i], b.arrayItems[i])) return false;
    for (const auto& [name, value] : a.objectMembers) {
        const auto* found = b.Find(name);
        if (!found || !equivalent(value, *found)) return false;
    }
    return true;
}

static int profiles(const std::filesystem::path& path, const std::filesystem::path& original) {
    int count = 0;
    GakuStage::State().assetsDir = path.wstring();
    for (const auto& entry : std::filesystem::directory_iterator(path)) {
        auto name = entry.path().filename().string();
        if (!name.ends_with(".vocal.json")) continue;
        name.resize(name.size() - 11);
        auto id = name.substr(0, name.find("-vocal-"));
        const auto file = GakuStage::NativeProfilePath(id, name.substr(id.size()));
        const auto full = (original / (name + ".performance.json")).u8string();
        Value a, b;
        std::string error;
        if (!GakuStage::ReadStageProfile(file, id, a, error) ||
            !GakuMotion::jsonlite::ParseFile(std::string(full.begin(), full.end()), b, error) ||
            !equivalent(a, b)) {
            std::cerr << name << " " << error << std::endl;
            return 5;
        }
        ++count;
    }
    std::cout << "Equivalent profiles: " << count << std::endl;
    return count == 242 ? 0 : 6;
}

// Run only against a disposable game layout populated with local cache fixtures.
int wmain(int argc, wchar_t** argv) {
    if (argc == 4 && std::wstring(argv[1]) == L"--profiles") return profiles(argv[2], argv[3]);
    if (argc < 3) return 2;
    const std::filesystem::path plugins(argv[1]);
    GakuStage::StageOctoCacheRepair repair;
    for (int i = 2; i < argc; ++i) {
        const auto request = std::filesystem::path(argv[i]).string();
        if (!repair.Start(plugins / L"GakuStage/Assets", plugins, true, request)) return 3;
        std::string result;
        do {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            result = repair.Status();
        } while (result.find("\"working\":true") != std::string::npos);
        std::cout << result << std::endl;
        if (result.find("\"error\":\"\"") == std::string::npos ||
            result.find("\"failed\":[]") == std::string::npos) return 4;
    }
}

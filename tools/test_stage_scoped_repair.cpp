// Test the real mount scanner and repair queue against an isolated game tree.
#include "../src/GakuStagePlugin.cpp"
#include <iostream>
#include <cassert>

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2 || argc == 3);
    namespace fs = std::filesystem;
    using Runner = GakuStage::LiveBundleMountRunner;
    const fs::path game(argv[1]);
    const auto plugins = game / L"GakuLoader/plugins";
    const auto assets = plugins / L"GakuStage/Assets";
    const auto cache = game / L"octo/v1/400";
    assert(!fs::exists(plugins) && !fs::exists(cache));
    fs::create_directories(assets);
    fs::create_directories(cache / L"other");
    std::ofstream(cache / L"other/unrelated") << "fixture";
    // Deliberately empty download index. Exercise the repair path without network.
    std::ofstream(assets.parent_path() / L"StageOctoObjects.tsv") << "";
    const auto row = [](std::string name, char id) {
        return name + ".bundle masked:1/41/" + std::string(32, id) + " 20 " + std::string(64, '0') + "\n";
    };
    std::ofstream(assets / L"venue.bundle.octo.tsv") << row("scene", 'a') << row("skip", 'c') << row("scene", 'a');
    std::ofstream(assets / L"performance.bundle.octo.tsv") << row("motion", 'b') << row("shared", 'b');
    const auto unrelated = assets / L"other.bundle.octo.tsv";
    std::ofstream(unrelated) << "corrupt unrelated manifest\n";
    GakuStage::StageOctoCacheRepair repair;
    auto finish = [&]() {
        for (int n=0;n<500;++n) {
            auto s = repair.Status();
            if (s.find("\"working\":false") != std::string::npos) {
                std::cout << s << std::endl;
                return s;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::abort();
    };
    Runner::MissingEntries empty;
    assert(!repair.Start(assets,plugins,true,{},&empty));
    for (bool venue : {true,false}) {
        auto progress = std::make_shared<Runner::CacheProgress>();
        auto result = Runner::ScanOctoCache(assets / (venue ? L"venue.bundle" : L"performance.bundle"),
            {L"scene.bundle",L"motion.bundle",L"shared.bundle"}, progress);
        assert(progress->scanned == 0 && result.missing.size() == (venue ? 1u : 2u));
        assert(repair.Start(assets,plugins,true,{},&result.missing));
        auto s = finish();
        assert(s.find("\"scope\":\"mount\"") != std::string::npos && s.find("\"error\":\"\"") != std::string::npos);
        assert(s.find("\"total\":1,") != std::string::npos && s.find("\"scanned\":0,") != std::string::npos);
        assert(s.find("skip.bundle") == std::string::npos);
        assert((s.find("scene.bundle") != std::string::npos) == venue);
        assert(s.find("\"failed\":[]") == std::string::npos);
    }
    assert(repair.Start(assets,plugins,false));
    assert(finish().find("\"error\":\"\"") == std::string::npos);
    std::ofstream(unrelated) << row("other", 'd');
    assert(repair.Start(assets,plugins,false));
    auto all = finish();
    assert(all.find("\"scope\":\"library\"") != std::string::npos);
    assert(all.find("\"total\":4,") != std::string::npos && all.find("other.bundle") != std::string::npos);
    assert(all.find("\"scanned\":0,") == std::string::npos);
    assert(all.find("\"missingBytes\":80,") != std::string::npos);
    assert(all.find("\"confirmation\":\"1\"") != std::string::npos);
    assert(!repair.Start(assets,plugins,true));
    assert(!repair.Start(assets,plugins,true,{},nullptr,"wrong"));
    std::ofstream(unrelated) << row("changed", 'e');
    assert(repair.Start(assets,plugins,true,{},nullptr,"1"));
    assert(finish().find("\"error\":\"\"") == std::string::npos);
    assert(!repair.Start(assets,plugins,true,{},nullptr,"1"));
    assert(repair.Start(assets,plugins,false));
    assert(finish().find("\"confirmation\":\"2\"") != std::string::npos);
    assert(repair.Start(assets,plugins,true,{},nullptr,"2"));
    auto confirmed = finish();
    assert(confirmed.find("\"error\":\"\"") != std::string::npos);
    assert(confirmed.find("\"phase\":\"repair\"") != std::string::npos);
    assert(!repair.Start(assets,plugins,true,{},nullptr,"2"));
    if (argc == 3) {
        const fs::path installed(argv[2]);
        for (auto name : {"env_3d_live_all004-00-noon.bundle", "tln_live_all-004-stage-performance.bundle"}) {
            std::unordered_set<std::wstring> needed{fs::path(name).wstring()};
            std::ifstream deps(installed / (std::string(name) + ".deps"));
            for (std::string dep; deps >> dep;) needed.insert(fs::path(dep).wstring());
            auto state = std::make_shared<Runner::CacheProgress>();
            auto original = Runner::ScanOctoCache(installed / name, needed, state);
            assert(!original.found.empty() && original.missing.empty() && state->scanned == 0);
            const std::string manifest = std::string(name) + ".octo.tsv";
            fs::copy_file(installed / manifest, assets / manifest);
            auto missing = Runner::ScanOctoCache(assets / name, needed, state);
            assert(!missing.missing.empty());
            auto item = missing.missing.begin()->second;
            fs::create_directories((cache / item.relative).parent_path());
            fs::copy_file(fs::u8path(original.found.at(item.name).path), cache / item.relative);
            auto repaired = Runner::ScanOctoCache(assets / name, {fs::path(item.name).wstring()}, state);
            assert(repaired.found.size() == 1 && repaired.missing.empty() && state->scanned == 0);
            std::cout << name << " verified=" << original.found.size() << " retry=1 scanned=0" << std::endl;
        }
    }
    std::cout << "PASS" << std::endl;
}


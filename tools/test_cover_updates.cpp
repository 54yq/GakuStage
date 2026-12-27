#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <iostream>

namespace GakuStage {
struct StageCoverTest {
    static void Run(const std::filesystem::path& ui) {
        StageCoverUpdates c;
        assert(c.Plan(ui));
        std::map<std::string,std::string> keys;
        size_t bundled=0;
        for(const auto& item:c.pending) {
            assert(keys.emplace(item.key,item.resource).second);
            if(!item.bundled.empty()) {
                ++bundled;
                assert(item.bundled.size()==32);
            }
        }
        assert(bundled>=630);
        for(std::string id:{"amao","ssmk","hume","fktn"}) {
            auto key="env_3d_live_all016-00-noon_"+id;
            assert(keys.at(key+"_live")=="img_general_live_music-all-"+id+"-016_true-end");
            assert(keys.at(key+"_jacket")=="img_general_music_jacket_all-"+id+"-016");
            auto ending="img_general_live_music-all-"+id+"-016_a";
            assert(keys.at(ending)==ending);
        }
        assert(keys.at("env_3d_live_unit001-00-night_live")=="img_general_live_music-unit-fktn-001_true-end");
        assert(!keys.contains("env_3d_live_unit001-00-night_fktn_live"));
        assert(!c.Safe("../unsafe"));
        assert(!c.Code("a../"));
        std::cout<<keys.size()<<" candidates, "<<bundled<<" packaged sources\n";
        auto first=c.pending.front();
        c.pending={first};
        c.Publish(first.key,std::string(32,'a'));
        auto prior=c.Json();
        for(int i=0;i<3;++i) c.Complete(false,5000,nullptr);
        assert(c.Json()==prior && c.pending.empty() && c.retryScan==305000);
        c.Publish(first.key,"");
        assert(c.Json()=="{}");
        std::cout<<"PASS cover mapping, retries, preservation and rollback\n";
    }
};
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=2) return 2;
    GakuStage::StageCoverTest::Run(argv[1]);
}

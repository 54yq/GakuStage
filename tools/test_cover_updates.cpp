#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <iostream>

namespace GakuStage {
struct StageCoverTest {
    static void Run(const std::filesystem::path& ui) {
        StageCoverUpdates c;
        assert(c.Plan(ui));
        auto& keys=c.resources;
        assert(keys.size()>=765 && c.pending.empty());
        assert(keys.at("env_3d_live_all001-00-noon_live")==keys.at("env_3d_live_all001-00-noon_hski_live"));
        assert(keys.at("env_3d_live_unit006-00-noon_jacket")=="img_general_music_jacket_unit-amaoatbm-006");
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
        std::cout<<keys.size()<<" mappings, no eager downloads\n";
        GakuMotion::jsonlite::Value want;
        std::string error;
        assert(GakuMotion::jsonlite::ParseText(R"(["env_3d_live_all016-00-noon_ssmk_live","env_3d_live_all016-00-noon_ssmk_live","../unsafe","not_a_resource","env_3d_live_all016-00-noon_amao_live"])",want,error));
        c.Want(&want); c.Schedule();
        assert(c.pending.size()==2 && c.pending.front().key.ends_with("ssmk_live"));
        want.arrayItems.erase(want.arrayItems.begin(),want.arrayItems.begin()+2);
        c.Want(&want); c.Schedule();
        assert(c.pending.size()==1 && c.pending.front().key.ends_with("amao_live"));
        auto first=c.pending.front();
        c.pending={first};
        c.Publish(first.key,std::string(32,'a'));
        auto prior=c.Json(); assert(prior!="{}");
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

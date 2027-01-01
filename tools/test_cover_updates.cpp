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
        assert(StageUpdate::Tag("v2.3.1") && !StageUpdate::Tag("v2.3.0-beta") &&
               !StageUpdate::Tag("v1/../../test") && !StageUpdate::Tag("v2..1"));
        StageUpdate updater;
        assert(updater.Begin({}, "2.3.0","v2.3.1",std::string(64,'g'))!=nullptr);
        c.Publish(first.key,std::string(32,'a'));
        auto prior=c.Json(); assert(prior!="{}");
        for(int i=0;i<3;++i) c.Complete(false,5000,nullptr);
        assert(c.Json()==prior && c.pending.empty() && c.retryScan==305000);
        c.Publish(first.key,"");
        assert(c.Json()=="{}");
        std::cout<<"PASS cover mapping, retries, preservation and rollback\n";
        auto dir=std::filesystem::temp_directory_path()/("stage-covers-"+std::to_string(GetCurrentProcessId()));
        assert(std::filesystem::create_directory(dir));
        std::string keep(32,'a'), old(32,'b'), extra(32,'c');
        auto png=[&](std::string hash){return dir/("octo-"+hash+".png");};
        auto shared=png(std::string(32,'d'));
        auto linked=dir/"linked";
        std::vector<std::filesystem::path> preserve{png(keep),png(extra),png("invalid"),
            png(old).wstring()+L".part",dir/"manual.png",shared};
        for(auto& file:preserve) std::ofstream(file).put('x');
        std::ofstream(png(keep),std::ios::binary).write("\x89PNG\r\n\x1a\n",8);
        std::filesystem::create_hard_link(shared,linked);
        std::ofstream(png(old)).put('x');
        auto run=[&](bool complete){
            StageCoverUpdates scan;
            scan.folder=dir;
            scan.database=705100;
            scan.revision=116;
            StageResourceVersion version;
            version.database=scan.database;
            version.revision=scan.revision;
            scan.resources={{"one","same"},{"two","same"},{"three","new"},{"four","more"},{"extra","singer"}};
            scan.BeginAudit();
            assert(scan.audit.size()==4);
            int count=0;
            auto lookup=[&](auto& name,auto& hit){
                ++count;
                hit.digest=name=="singer"?extra:keep;
                return complete || count!=4;
            };
            scan.AuditStep(lookup,nullptr);
            assert(count==3 && std::filesystem::exists(png(old)));
            for(int i=0;i<10 && scan.auditing;++i) scan.AuditStep(lookup,nullptr);
            assert(!scan.auditing && count==4 && scan.removed==size_t(complete));
            const auto* index=scan.LocalIndex(version);
            assert(bool(index)==complete);
            if(index) {
                GakuMotion::jsonlite::Value entries;
                assert(GakuMotion::jsonlite::ParseText(*index,entries,error));
                assert(entries.StringPath("one","")==keep && entries.StringPath("two","")==keep);
                assert(!entries.Find("extra") && entries.objectMembers.size()==4);
                ++version.revision;
                assert(!scan.LocalIndex(version));
            }
            assert(std::filesystem::exists(png(old))!=complete);
            for(auto& file:preserve) assert(std::filesystem::exists(file));
        };
        run(false);
        run(true);
        // A network wait must not delay a different key that is already cached.
        StageCoverUpdates warm;
        warm.folder=dir;
        warm.resources={{"cached","same"},{"absent","other"}};
        warm.visible={"absent","cached"};
        warm.probe={"absent","cached"};
        warm.ProbeCached([&](auto& name,auto& hit){hit.digest=name=="same"?keep:extra;return true;});
        assert(warm.Json()=="{\"cached\":\""+keep+"\"}");
        warm.folder=dir/"covers";
        warm.database=705100;
        warm.revision=116;
        warm.indexReady=true;
        warm.SaveIndex(1000);
        warm.Shutdown();
        GakuMotion::jsonlite::Value saved;
        assert(warm.Read(dir/"stage-cover-index.json",saved));
        assert(saved.StringPath("revision","")=="705100-116" && saved.StringPath("entries.cached","")==keep);
        std::filesystem::remove(dir/"stage-cover-index.json");
        std::cout<<"PASS independent disk hits, persistent mapping and update input guards\n";
        std::filesystem::remove(linked);
        for(auto& file:preserve) std::filesystem::remove(file);
        assert(std::filesystem::remove(dir));
        std::cout<<"PASS partial metadata, stale digest, aliases, discovery, links and user files\n";
    }
};
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=2) return 2;
    GakuStage::StageCoverTest::Run(argv[1]);
}

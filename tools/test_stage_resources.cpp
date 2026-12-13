#include "../src/StageResources.hpp"
#include <cassert>
#include <cstdio>
using namespace GakuStage;
namespace fs = std::filesystem;
int wmain(int argc,wchar_t** argv){
    assert(argc==3);
    auto root=fs::absolute(argv[1]);
    stageResources.Bind(root);
    std::vector<fs::path> files;
    assert(stageResources.Names(root,files) && !files.empty());
    size_t json=0, vocals=0, deps=0, bundles=0;
    for(auto& path:files){
        assert(stageResources.Has(path));
        std::string data, error;
        assert(stageResources.Read(path,data));
        auto loose=fs::path(argv[2])/path.filename();
        std::ifstream f(loose,std::ios::binary);
        assert(f && data==std::string(std::istreambuf_iterator<char>(f),{}));
        auto s=path.u8string();
        std::string key(s.begin(),s.end());
        if(key.ends_with(".json")){
            GakuMotion::jsonlite::Value v;
            assert(stageResources.Json(key,v,error) && v.IsObject());
            ++json;
            if(key.ends_with(".vocal.json")){
                auto base=root/(v.StringPath("stage","")+".performance.json");
                assert(stageResources.Has(base));++vocals;
            }
        }else if(key.ends_with(".deps")){
            auto index=path;index.replace_extension(".octo.tsv");
            assert(stageResources.Has(index));++deps;
        }else ++bundles;
    }
    assert(deps==bundles && !stageResources.Has(root/"missing.performance.json"));
    printf("PASS %zu records %zu json %zu vocal %zu dependency pairs\n",files.size(),json,vocals,deps);
}
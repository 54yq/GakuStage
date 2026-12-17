#include "../src/LiveWarmup.hpp"
#include <cassert>
#include <iostream>
using namespace GakuStage;

int main(int argc,char** argv) {
    assert(argc==2 || argc==3);
    std::ifstream file(std::filesystem::path(argv[1]),std::ios::binary);
    std::string plan((std::istreambuf_iterator<char>(file)),{});
    auto profile=[&](std::string stage,std::string body) {
        std::string error;
        LiveWarmup::Value v;
        assert(GakuMotion::jsonlite::ParseText("{\"stage\":\""+stage+
            "\",\"timeline\":\"tln_live_hmsz-006-stage-performance.bundle\",\"warmup\":"+body+"}",v,error));
        return v;
    };
    const auto id="env_3d_live_hmsz006-00-noon";
    assert(!LiveWarmup{}.Read(profile(id,"null"),79));
    assert(!LiveWarmup{}.Read(profile("other",plan),79));
    assert(!LiveWarmup{}.Read(profile(id,plan),78));
    auto bad=plan;
    bad.replace(bad.find("_BaseMap"),8,"_Unknown");
    assert(!LiveWarmup{}.Read(profile(id,bad),79));
    LiveWarmup warm;
    assert(warm.Read(profile(id,plan),79) && warm.materials.size()==29);
    if (argc==3) {
        std::ifstream profiles(std::filesystem::path(argv[2]),std::ios::binary);
        std::string line,error;
        unsigned total=0, cameraOnly=0;
        while (std::getline(profiles,line)) {
            LiveWarmup::Value p;
            assert(GakuMotion::jsonlite::ParseText(line,p,error));
            int count=p.Find("warmup")->IntPath("cameras",-1);
            LiveWarmup instance;
            assert(count>=0 && instance.Read(p,count));
            assert(!LiveWarmup{}.Read(p,count+1));
            if (instance.materials.empty()) ++cameraOnly;
            ++total;
        }
        assert(total && cameraOnly);
        std::cout<<total<<" Live plans, "<<cameraOnly<<" with no matching particle material OK\n";
    }
    int textures[2]{}, calls=0, slots=0;
    auto touch=[&](void* t){++calls; return t==textures;};
    for (auto& [name,keys]:warm.materials) {
        for (int i=0;i<3;++i) warm.Material(&keys,[&](void*){return name;},
            [](void*){return 1;},[&](void*,const char*){return &textures[slots++%2];},touch);
    }
    assert(calls==2 && warm.resident==1 && warm.matched==29 && warm.passes==29);
    std::cout<<"Warmup: profile guards, "<<warm.matched<<" materials, "<<slots
             <<" texture slots, duplicate and unavailable handles OK\n";
}

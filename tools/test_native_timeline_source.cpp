#define GAKUSTAGE_TEST_NATIVE_CACHE
#include "../src/GakuStagePlugin.cpp"
#include <iostream>

int wmain(int argc,wchar_t** argv) {
    using namespace GakuStage;
    if (argc!=3) return 2;
    const std::filesystem::path plugins(argv[1]);
    const auto assets=plugins/L"GakuStage"/L"Assets";
    stageResources.Bind(assets);
    StageOctoCacheRepair worker;
    std::ifstream index{std::filesystem::path(argv[2])};
    std::string name, relative;
    while(index >> name >> relative) worker.testOcto[name]=relative;
    std::ifstream input(assets.parent_path()/L"Prepare"/L"requests.tsv");
    UnityIl2CppBridge bridge{};
    bridge.runtimeThread.store(GetCurrentThreadId());
    static int marker;
    static std::string opened;
    static bool reject;
    bridge.mLoadFromFileAsync=&marker;
    bridge.stringNew=[](const char* path)->void* {opened=path;return &marker;};
    bridge.runtimeInvoke=[](void* method, void*, void**, void**)->void* {
        return method==&marker && !reject ? &marker : nullptr;
    };
    bridge.gcNew=[](void* object,bool){return object;};
    std::set<std::string> timelines, extra;
    unsigned count=0;
    for (std::string line; std::getline(input,line);) {
        std::istringstream fields(line);
        std::string id,target,source,key,sha;
        uint64_t size{};
        if (!(fields>>id>>target>>source>>key>>size>>sha)) return 3;
        if (!NativeTimelineSource::Ordinary(target)) continue;
        if (!worker.Start(assets,plugins,true,id)) return 4;
        std::string status;
        do {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            status=worker.Status();
        } while(status.find("\"working\":true")!=std::string::npos);
        auto data=worker.Prepared(assets/target);
        auto expected=(plugins.parent_path().parent_path()/L"octo/v1/400"/key).u8string();
        if(!data || data->mapping || data->data || data->original.timeline.name!=source ||
            data->original.timeline.path!=std::string(expected.begin(),expected.end())) {
            std::cerr<<id<<" "<<status<<std::endl;
            return 5;
        }
        for (const auto& asset:data->original.extra) {
            if (NativeTimelineSource::Replaced(asset.name) || asset.path.empty()) return 6;
            extra.insert(asset.name);
        }
        for(bool failure:{false,true}) {
            LiveBundleMountRunner runner;
            runner.dependencies={data->path};
            runner.timelineMemory=data;
            opened.clear();
            reject=failure;
            if(runner.OpenNextBundle(bridge)==failure || opened!=data->original.timeline.path ||
               opened==data->path || runner.openingTimelineMemory) return 9;
            runner.opHandle=nullptr;
        }
        worker.Consume(data);
        if(worker.Prepared(assets/target)) return 7;
        ++count;timelines.insert(target);
    }
    std::cout<<"routes="<<count<<" original="<<timelines.size()<<" extra="<<extra.size()<<std::endl;
    return (count && !timelines.empty() && !extra.empty())?0:8;
}

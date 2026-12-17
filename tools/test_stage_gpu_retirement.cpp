#include "StageGpuRetirement.hpp"
#include <cassert>
#include <vector>
#include <string>
struct Runner {
    enum class Step {Idle, UnloadingScene};
    Step step{};
    bool detachedAssetsPending{}, opHandle{}, mountedSceneHandle{}, bundleHandle{};
    std::vector<int> dependencyHandles, borrowedDependencyHandles;
    std::string pendingBundlePath;
};
int main() {
    Runner a, b;
    auto take = [&]{return GakuStage::TakePhotographySweep(a,b,false,false);};
    assert(!take());
    for (int i=0;i<100;++i) {
        a.detachedAssetsPending=true;
        assert(!GakuStage::TakePhotographySweep(a,b,true,false));
        assert(!GakuStage::TakePhotographySweep(a,b,false,true));
        b.step=Runner::Step::UnloadingScene;
        assert(!take());
        b.step=Runner::Step::Idle;
        for(auto* r : {&a,&b}) {
            for(auto* flag : {&r->opHandle,&r->mountedSceneHandle,&r->bundleHandle}) {
                *flag=true;
                assert(!take());
                *flag=false;
            }
            r->pendingBundlePath="next";
            assert(!take());
            r->pendingBundlePath.clear();
            r->dependencyHandles.push_back(1);
            assert(!take());
            r->dependencyHandles.clear();
            r->borrowedDependencyHandles.push_back(1);
            assert(!take());
            r->borrowedDependencyHandles.clear();
        }
        assert(a.detachedAssetsPending);
        b.detachedAssetsPending=true;
        assert(take());
        assert(!take());
    }
}

#pragma once
namespace GakuStage {
template<class Runner>
bool TakePhotographySweep(Runner& stage, Runner& live, bool photography, bool pending) {
    if ((!stage.detachedAssetsPending && !live.detachedAssetsPending) || photography || pending)
        return false;
    const auto drained = [](const Runner& r) {
        return r.step == Runner::Step::Idle && !r.opHandle && !r.mountedSceneHandle &&
            !r.bundleHandle && r.dependencyHandles.empty() && r.borrowedDependencyHandles.empty() &&
            r.pendingBundlePath.empty();
    };
    if (!drained(stage) || !drained(live)) return false;
    stage.detachedAssetsPending = live.detachedAssetsPending = false;
    return true;
}
}

#pragma once
#include "ActorLayout.hpp"
#include "StageEvaluationGraph.hpp"
#include "UnityStageRuntime.hpp"
#include <GakuBurstBridge.h>
#include <bit>

#if __has_include(<GbbEvaluationTrace.h>)
namespace GakuStage {

class StageSwingTime {
public:
    struct Actor { void* player{}; bool imported{}; };
    static constexpr size_t jobCapacity = nativeActorSlots * StageEvaluationGraph::MaxSwingRoots;

private:
    std::array<GbbSwingIsolationTarget, jobCapacity> all{}, primary{}, duplicate{};
    uint32_t allCount{}, primaryCount{}, duplicateCount{}, observedDuplicates{};
    GbbBeginStageSwingClockFn begin{};
    GbbEndStageSwingClockFn end{};
    GbbReleaseStageSwingClockFn release{};
    GbbBeginSwingIsolationFn beginIsolation{};
    GbbEndSwingIsolationFn endIsolation{};
    GbbBeginStageSwingResetFn beginReset{};
    GbbEndStageSwingResetFn endReset{};
    std::optional<double> lastTime;
    GbbStageSwingClockReport last{};
    uint64_t outerTotal{}, dynamicTotal{}, skippedTotal{}, resetsTotal{};
    float lastDelta{};
    bool active{};

    static HMODULE Bridge(const std::wstring& pluginsDir) {
        const auto path = (std::filesystem::path(pluginsDir) / L"GakuBurstBridge.dll").wstring();
        if (auto* loaded = GetModuleHandleW(path.c_str())) return loaded;
        return LoadLibraryExW(path.c_str(), nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    }

    class Isolation {
        GbbEndSwingIsolationFn end{};
    public:
        explicit Isolation(GbbEndSwingIsolationFn release) : end(release) {}
        ~Isolation() { if (end) end(); }
        Isolation(const Isolation&) = delete;
        Isolation& operator=(const Isolation&) = delete;
        uint32_t Finish() { return std::exchange(end, nullptr)(); }
    };

public:
    static int Preflight(const std::wstring& pluginsDir) {
        const auto module = Bridge(pluginsDir);
        const auto prepare = module ? reinterpret_cast<GbbPrepareStageSwingFn>(
            GetProcAddress(module, "GakuBurstBridge_PrepareStageSwing")) : nullptr;
        return prepare ? prepare() : GBB_E_UNAVAILABLE;
    }

    void Stop() {
        if (active && release) release();
        active = false;
        lastTime.reset();
    }

    void CastChanged() {
        Stop();
        allCount = primaryCount = duplicateCount = observedDuplicates = 0;
    }

    bool FindJobs(UnityIl2CppBridge& il, const std::array<Actor, nativeActorSlots>& cast,
                  const std::wstring& pluginsDir) {
        if (allCount) return true;
        const auto module = Bridge(pluginsDir);
        if (!module) return false;
        begin = reinterpret_cast<GbbBeginStageSwingClockFn>(GetProcAddress(module, "GakuBurstBridge_BeginStageSwingClock"));
        end = reinterpret_cast<GbbEndStageSwingClockFn>(GetProcAddress(module, "GakuBurstBridge_EndStageSwingClock"));
        release = reinterpret_cast<GbbReleaseStageSwingClockFn>(GetProcAddress(module, "GakuBurstBridge_ReleaseStageSwingClock"));
        beginIsolation = reinterpret_cast<GbbBeginSwingIsolationFn>(GetProcAddress(module, "GakuBurstBridge_BeginSwingIsolation"));
        endIsolation = reinterpret_cast<GbbEndSwingIsolationFn>(GetProcAddress(module, "GakuBurstBridge_EndSwingIsolation"));
        beginReset = reinterpret_cast<GbbBeginStageSwingResetFn>(GetProcAddress(module, "GakuBurstBridge_BeginStageSwingReset"));
        endReset = reinterpret_cast<GbbEndStageSwingResetFn>(GetProcAddress(module, "GakuBurstBridge_EndStageSwingReset"));
        const auto snapshot = reinterpret_cast<GbbSnapshotEvaluationJobFn>(
            GetProcAddress(module, "GakuBurstBridge_SnapshotEvaluationJob"));
        if (!begin || !end || !release || !snapshot || !beginIsolation || !endIsolation) return false;
        const std::array<void*, GBB_EVAL_BONES> noTransforms{};
        StageEvaluationGraph graph(il, nullptr, noTransforms, snapshot);
        for (const auto& actor : cast) {
            if (!actor.player) continue;
            const auto jobs = graph.FindSwingRoots(actor.player);
            if (!jobs.front().job_key) {
                allCount = primaryCount = duplicateCount = 0;
                return false;
            }
            const auto first = primaryCount;
            for (const auto& job : jobs) {
                if (!job.job_key) break;
                all[allCount++] = job;
                const bool isDuplicate = actor.imported && std::any_of(primary.begin() + first,
                    primary.begin() + primaryCount, [&](const auto& other) { return other.dynamic_key == job.dynamic_key; });
                if (isDuplicate) duplicate[duplicateCount++] = job;
                else primary[primaryCount++] = job;
            }
        }
        return allCount > 0;
    }

    float Delta(double time, bool paused, bool discontinuity) {
        float step{};
        if (!paused && !discontinuity && lastTime && time > *lastTime)
            step = static_cast<float>(std::min(time - *lastTime, .05));
        if (paused || discontinuity) Stop();
        lastTime = time;
        return step;
    }

    template<class Evaluate>
    bool SamplePose(Evaluate evaluate) {
        if (!allCount || !beginIsolation || !endIsolation || beginIsolation(all.data(), allCount) != GBB_OK)
            return false;
        Isolation scope{endIsolation};
        const bool sampled = evaluate();
        return scope.Finish() >= allCount && sampled;
    }

    template<class Evaluate>
    bool Sample(float step, Evaluate evaluate, bool reset = false) {
        const bool isolate = duplicateCount > 0;
        if (isolate && beginIsolation(duplicate.data(), duplicateCount) != GBB_OK) return false;
        Isolation scope{isolate ? endIsolation : nullptr};
        const bool doReset = reset && primaryCount && beginReset && endReset &&
            beginReset(primary.data(), primaryCount) == GBB_OK;
        const bool clock = step > 0.f && primaryCount && begin && end &&
            begin(primary.data(), primaryCount, step) == GBB_OK;
        if (clock) active = true;
        const bool ok = evaluate();
        if (clock) {
            end(&last);
            lastDelta = step;
            outerTotal += last.outer_reads;
            dynamicTotal += last.dynamic_reads;
        }
        if (doReset) resetsTotal += endReset();
        observedDuplicates = isolate ? scope.Finish() : 0;
        skippedTotal += observedDuplicates;
        // Reacquire identities if Unity replaced its job data at a graph boundary.
        if ((clock && (!last.outer_jobs || !last.dynamic_jobs)) ||
            (isolate && observedDuplicates < duplicateCount))
            allCount = primaryCount = duplicateCount = 0;
        return ok;
    }

    std::string Report() const {
        return R"({"delta":)" + std::to_string(lastDelta) +
            R"(,"outerReads":)" + std::to_string(last.outer_reads) +
            R"(,"dynamicReads":)" + std::to_string(last.dynamic_reads) +
            R"(,"outerJobs":)" + std::to_string(std::popcount(last.outer_jobs)) +
            R"(,"dynamicJobs":)" + std::to_string(std::popcount(last.dynamic_jobs)) +
            R"(,"outerTotal":)" + std::to_string(outerTotal) +
            R"(,"dynamicTotal":)" + std::to_string(dynamicTotal) +
            R"(,"primaryJobs":)" + std::to_string(primaryCount) +
            R"(,"duplicateJobs":)" + std::to_string(duplicateCount) +
            R"(,"resetsTotal":)" + std::to_string(resetsTotal) +
            R"(,"isolatedThisSample":)" + std::to_string(observedDuplicates) +
            R"(,"isolatedTotal":)" + std::to_string(skippedTotal) + '}';
    }
};

} // namespace GakuStage
#else
namespace GakuStage {
class StageSwingTime {
public:
    struct Actor { void* player{}; bool imported{}; };
    static int Preflight(const std::wstring&) { return GBB_E_UNAVAILABLE; }
    void CastChanged() {}
    bool FindJobs(UnityIl2CppBridge&, const std::array<Actor, nativeActorSlots>&, const std::wstring&) { return false; }
    float Delta(double, bool, bool) { return 0.f; }
    template<class Evaluate> bool SamplePose(Evaluate) { return false; }
    template<class Evaluate> bool Sample(float, Evaluate evaluate, bool) { return evaluate(); }
    std::string Report() const { return R"({"status":"bridge_headers_unavailable"})"; }
};
}
#endif


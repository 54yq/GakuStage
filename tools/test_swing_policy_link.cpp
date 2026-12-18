#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

struct MockSwingHost {
    bool serviceAvailable = true;
    uint32_t providerAvailable = 1;
    uint64_t nextLeaseId = 100;
    uint64_t activeLeaseId = 0;
    uint32_t leaseState = GAKU_SWING_LEASE_NONE;
    uint32_t acquireCalls = 0;
    uint32_t submitCalls = 0;
    uint32_t releaseCalls = 0;
    uint32_t statsCalls = 0;
    GakuStatus nextSubmitStatus = GAKU_OK;
    GakuSwingPolicyRequestV1 lastReq{};
    struct SavedSlot {
        const void* listKey{};
        uint32_t bindingKind{};
        std::vector<unsigned char> binding;
    };
    std::vector<SavedSlot> lastSlots;
    GakuSwingRuntimeStatsV1 runtimeStats{
        GAKU_SWING_POLICY_VERSION,
        sizeof(GakuSwingRuntimeStatsV1),
        1, // available
        1, // smooth
        2, // boundCount
        GAKU_SWING_POLICY_MODE_AUTO_SMOOTH,
        60,
        0,
        10, // matches
        20, // steps
        5,  // holds
        1,  // repaired
        2,  // warmSteps
        0,  // invalid
        3,  // duplicates
    };
    std::string lastOwnerId;
    uint32_t lastScope = 0;
    uint32_t lastAcquireFlags = 0;

    static GakuStatus GAKU_CALL AcquireLease(void* ctx, const char* ownerId, uint32_t scope,
                                             uint32_t acquireFlags, uint64_t* outLeaseId,
                                             uint32_t* outLeaseState) {
        auto* self = static_cast<MockSwingHost*>(ctx);
        ++self->acquireCalls;
        self->lastOwnerId = ownerId ? ownerId : "";
        self->lastScope = scope;
        self->lastAcquireFlags = acquireFlags;
        self->activeLeaseId = self->nextLeaseId++;
        self->leaseState = GAKU_SWING_LEASE_ACTIVE;
        *outLeaseId = self->activeLeaseId;
        *outLeaseState = self->leaseState;
        return GAKU_OK;
    }

    static GakuStatus GAKU_CALL SubmitPolicy(void* ctx, uint64_t leaseId,
                                             const GakuSwingPolicyRequestV1* req) {
        auto* self = static_cast<MockSwingHost*>(ctx);
        ++self->submitCalls;
        if (!self->activeLeaseId || leaseId != self->activeLeaseId ||
            self->leaseState == GAKU_SWING_LEASE_REVOKED) {
            return GAKU_E_UNAVAILABLE;
        }
        if (self->nextSubmitStatus != GAKU_OK) return self->nextSubmitStatus;
        assert(req->abiVersion == GAKU_SWING_POLICY_VERSION);
        assert(req->structSize == sizeof(GakuSwingPolicyRequestV1));
        assert(req->slotCount > 0 && req->slots != nullptr);
        self->lastReq = *req;
        self->lastSlots.clear();
        for (uint32_t i = 0; i < req->slotCount; ++i) {
            const auto& s = req->slots[i];
            assert(s.abiVersion == GAKU_SWING_POLICY_VERSION);
            assert(s.structSize == sizeof(GakuSwingSlotTargetV1));
            assert(s.listKey != nullptr);
            if (s.bindingData) {
                assert(s.bindingSize > 0);
            } else {
                assert(s.bindingSize == 0);
            }
            SavedSlot saved;
            saved.listKey = s.listKey;
            saved.bindingKind = s.bindingKind;
            if (s.bindingData && s.bindingSize > 0) {
                const auto* p = static_cast<const unsigned char*>(s.bindingData);
                saved.binding.assign(p, p + s.bindingSize);
            }
            self->lastSlots.push_back(std::move(saved));
        }
        return GAKU_OK;
    }

    static GakuStatus GAKU_CALL GetLeaseState(void* ctx, uint64_t leaseId, uint32_t* outState) {
        auto* self = static_cast<MockSwingHost*>(ctx);
        *outState = (leaseId == self->activeLeaseId) ? self->leaseState : GAKU_SWING_LEASE_REVOKED;
        return GAKU_OK;
    }

    static GakuStatus GAKU_CALL ReleaseLease(void* ctx, uint64_t leaseId) {
        auto* self = static_cast<MockSwingHost*>(ctx);
        ++self->releaseCalls;
        if (leaseId == self->activeLeaseId) {
            self->activeLeaseId = 0;
            self->leaseState = GAKU_SWING_LEASE_REVOKED;
        }
        return GAKU_OK;
    }

    static GakuStatus GAKU_CALL GetSnapshot(void* ctx, uint32_t outputSize,
                                            GakuSwingPolicySnapshotV1* out) {
        auto* self = static_cast<MockSwingHost*>(ctx);
        if (outputSize < sizeof(GakuSwingPolicySnapshotV1)) return GAKU_E_SIZE;
        *out = {};
        out->abiVersion = GAKU_SWING_POLICY_VERSION;
        out->structSize = sizeof(GakuSwingPolicySnapshotV1);
        out->providerAvailable = self->providerAvailable;
        return GAKU_OK;
    }

    static GakuStatus GAKU_CALL GetRuntimeStats(void* ctx, uint32_t outputSize,
                                                GakuSwingRuntimeStatsV1* out) {
        auto* self = static_cast<MockSwingHost*>(ctx);
        ++self->statsCalls;
        if (outputSize < sizeof(GakuSwingRuntimeStatsV1)) return GAKU_E_SIZE;
        if (!self->providerAvailable) return GAKU_E_UNAVAILABLE;
        *out = self->runtimeStats;
        return GAKU_OK;
    }

    static GakuStatus Query(void* hostCtx, const char* name, uint32_t version,
                            uint32_t outputSize, void* output) {
        auto* self = static_cast<MockSwingHost*>(hostCtx);
        if (!self->serviceAvailable) return GAKU_E_UNAVAILABLE;
        if (std::strcmp(name, GAKU_SERVICE_SWING_POLICY) != 0) return GAKU_E_UNAVAILABLE;
        if (version != GAKU_SWING_POLICY_VERSION) return GAKU_E_VERSION;
        if (outputSize < sizeof(GakuSwingPolicyServiceV1)) return GAKU_E_SIZE;
        auto* svc = static_cast<GakuSwingPolicyServiceV1*>(output);
        *svc = {};
        svc->abiVersion = GAKU_SWING_POLICY_VERSION;
        svc->structSize = sizeof(GakuSwingPolicyServiceV1);
        svc->context = self;
        svc->acquireLease = &AcquireLease;
        svc->submitPolicy = &SubmitPolicy;
        svc->getLeaseState = &GetLeaseState;
        svc->releaseLease = &ReleaseLease;
        svc->getSnapshot = &GetSnapshot;
        svc->getRuntimeStats = &GetRuntimeStats;
        return GAKU_OK;
    }

    GakuHostApi Api() {
        GakuHostApi host{};
        host.abiVersion = GAKU_ABI_VERSION;
        host.structSize = sizeof(GakuHostApi);
        host.hostContext = this;
        host.queryService = &Query;
        return host;
    }
};

struct MockFallback {
    static inline int calls = 0;
    static inline StageSwingPolicy last{};
    static inline bool returnActive = true;

    static bool Send(const StageSwingPolicy* p, StageSwingStats* s) {
        ++calls;
        last = *p;
        if (s) {
            s->available = 1;
            s->smooth = 1;
            s->bound = p->slots[0].list ? 1 : 0;
            s->matches += 5;
            s->steps += 5;
        }
        return returnActive && p->slots[0].list != nullptr;
    }
};

} // namespace

namespace GakuStage {
struct SwingPolicyLinkTest {
    static void Run(MockSwingHost& mock, const GakuHostApi& host) {
        NativePerformance perf;
        perf.liveWind.physics.Open(&host);
        assert(perf.liveWind.physics.hasService);
        assert(perf.liveWind.physics.send == nullptr);

        // SyncJobs must execute even when physics.send is nullptr
        struct FakeActor { int id{}; void* animation{}; bool actorsAdded{}; };
        std::array<FakeActor, 1> emptyActors{};
        std::array<int, 3> cast{0, 0, 0};
        UnityIl2CppBridge il;
        perf.liveWind.settings.mode = 0;
        perf.liveWind.settings.hz = 120;
        perf.liveWind.SyncJobs(il, emptyActors, cast, false);
        assert(mock.submitCalls == 0); // no slots yet

        // Simulate bound slot + 1s response window for SwingReady() -> 120 FPS unlock
        int key = 42;
        perf.liveWind.physics.policy.slots[0].list = &key;
        perf.liveWind.physics.Publish();
        assert(perf.liveWind.physics.active);
        assert(perf.liveWind.physics.stats.available == 1);
        assert(!perf.SwingReady()); // waiting for first 1s sample window

        perf.liveWind.physics.last = GetTickCount64() - 1001;
        mock.runtimeStats.matches += 60;
        mock.runtimeStats.steps += 60;
        perf.liveWind.physics.Publish();
        assert(perf.SwingReady());

        // Verify StageFrameCap does not fall back to 60 FPS when SwingReady() is true
        StageFrameCap cap;
        GakuMotion::jsonlite::Value cfg;
        std::string err;
        assert(GakuMotion::jsonlite::ParseText(R"({"physics":0,"hz":120})", cfg, err));
        struct MockUnity {
            int rate = 60, vs = 1;
            void* FindClass(const char*, const char*) { return this; }
            void* classGetMethod(void*, const char* name, int) { return const_cast<char*>(name); }
            void* objectUnbox(void* p) { return p; }
            void* Invoke(void* m, void*, void** args = nullptr) {
                bool isSync = std::strstr(static_cast<const char*>(m), "Sync") != nullptr;
                int* p = isSync ? &vs : &rate;
                if (args) *p = *static_cast<int*>(args[0]);
                return p;
            }
        } unity;
        const auto tmp = std::filesystem::temp_directory_path() / ("gakustage_swing_test_" + std::to_string(GetTickCount64()));
        cap.Load(tmp);
        assert(cap.Save("120", &cfg) == nullptr);
        cap.Tick(unity, true, 1000, !perf.SwingReady());
        assert(unity.rate == 120);
        assert(cap.Status().find(R"("fallback":false)") != std::string::npos);

        // If SwingReady drops, StageFrameCap falls back to 60 FPS
        perf.CloseSwing();
        assert(!perf.SwingReady());
        assert(mock.releaseCalls == 1);
        cap.Tick(unity, true, 2000, !perf.SwingReady());
        assert(unity.rate == 60);
        assert(cap.Status().find(R"("fallback":true)") != std::string::npos);
        std::error_code ec;
        std::filesystem::remove_all(tmp, ec);
    }
};
} // namespace GakuStage

int main() {
    using namespace GakuStage;

    // 1. Primary path: gakuloader.swing-policy v1
    {
        MockSwingHost mock;
        const GakuHostApi host = mock.Api();

        StagePhysicsLink link;
        link.Open(&host);
        assert(link.hasService);
        assert(link.Connected());
        assert(link.send == nullptr);
        assert(mock.acquireCalls == 1);
        assert(mock.lastOwnerId == "GakuStage");
        assert(mock.lastScope == GAKU_SWING_POLICY_SCOPE_SLOTS);
        assert(mock.lastAcquireFlags == GAKU_SWING_POLICY_ACQUIRE_DEFAULT);

        // No slots yet: submitPolicy must NOT be called
        link.Publish();
        assert(mock.submitCalls == 0);
        assert(!link.active);
        assert(link.stats.available == 1);
        assert(link.stats.bound == 2);
        assert(link.stats.matches == 10);
        assert(link.stats.repaired == 1);
        assert(link.stats.warmSteps == 2);
        assert(link.stats.duplicates == 3);

        // Populate slots (including a duplicate listKey that must be deduplicated)
        int keyA = 1, keyB = 2;
        link.policy.mode = 0; // AUTO_SMOOTH
        link.policy.hz = 120;
        link.policy.interpolate = 1;
        link.policy.warm = 1;
        link.policy.seek = 7;
        link.policy.slots[0].list = &keyA;
        link.policy.slots[0].bytes = 8;
        for (unsigned i = 0; i < 8; ++i) link.policy.slots[0].binding[i] = static_cast<unsigned char>(0xA0 + i);
        link.policy.slots[1].list = &keyB;
        link.policy.slots[1].bytes = 0;
        link.policy.slots[2].list = &keyA; // duplicate
        link.policy.slots[2].bytes = 4;

        link.Publish();
        assert(mock.submitCalls == 1);
        assert(link.active);
        assert(mock.lastReq.mode == GAKU_SWING_POLICY_MODE_AUTO_SMOOTH);
        assert(mock.lastReq.targetHz == 120);
        assert(mock.lastReq.policyFlags == (GAKU_SWING_POLICY_FLAG_INTERPOLATE | GAKU_SWING_POLICY_FLAG_WARM_ON_SEEK));
        assert(mock.lastReq.seekGeneration == 7);
        assert(mock.lastReq.slotCount == 2);
        assert(mock.lastSlots[0].listKey == &keyA);
        assert(mock.lastSlots[0].bindingKind == GAKU_SWING_BINDING_ACTOR_MANAGE_PROPERTY);
        assert(mock.lastSlots[0].binding.size() == 8 && mock.lastSlots[0].binding[3] == 0xA3);
        assert(mock.lastSlots[1].listKey == &keyB);
        assert(mock.lastSlots[1].bindingKind == GAKU_SWING_BINDING_NONE);
        assert(mock.lastSlots[1].binding.empty());

        // Steady-state Publish() must NOT call submitPolicy again
        mock.runtimeStats.matches += 10;
        mock.runtimeStats.steps += 20;
        link.Publish();
        assert(mock.submitCalls == 1);
        assert(link.active);

        // Mode 1 (FIXED_HZ) and Mode 2 (NATIVE) mapping
        link.policy.mode = 1;
        link.policy.hz = 90;
        link.policy.interpolate = 0;
        link.policy.warm = 0;
        link.policy.seek = 8;
        link.Publish();
        assert(mock.submitCalls == 2);
        assert(mock.lastReq.mode == GAKU_SWING_POLICY_MODE_FIXED_HZ);
        assert(mock.lastReq.targetHz == 90);
        assert(mock.lastReq.policyFlags == GAKU_SWING_POLICY_FLAG_NONE);
        assert(mock.lastReq.seekGeneration == 8);

        link.policy.mode = 2;
        link.Publish();
        assert(mock.submitCalls == 3);
        assert(mock.lastReq.mode == GAKU_SWING_POLICY_MODE_NATIVE);

        // Overridden lease (e.g., VideoExporter exclusive) remains active without re-acquire
        mock.leaseState = GAKU_SWING_LEASE_OVERRIDDEN;
        link.Publish();
        assert(link.active);
        assert(mock.acquireCalls == 1);

        // Revoked lease triggers re-acquire and resubmit on next Publish
        mock.leaseState = GAKU_SWING_LEASE_REVOKED;
        link.Publish();
        assert(mock.acquireCalls == 2);
        assert(mock.submitCalls == 4);
        assert(link.active);

        // Clearing all slots releases the lease cleanly
        link.policy.slots[0] = {};
        link.policy.slots[1] = {};
        link.policy.slots[2] = {};
        link.Publish();
        assert(mock.releaseCalls == 1);
        assert(mock.activeLeaseId == 0);
        assert(!link.active);
        assert(!link.responding);

        // Re-populating slots re-acquires and submits
        link.policy.slots[0].list = &keyA;
        link.Publish();
        assert(mock.acquireCalls == 3);
        assert(mock.submitCalls == 5);
        assert(link.active);

        // Close() releases lease
        link.Close();
        assert(mock.releaseCalls == 2);
        assert(mock.activeLeaseId == 0);
        assert(!link.hasService);
        assert(!link.active);
    }

    // 2. Fallback when providerAvailable == 0 or service unavailable
    {
        MockSwingHost mock;
        mock.providerAvailable = 0;
        const GakuHostApi host = mock.Api();
        StagePhysicsLink link;
        link.Open(host);
        assert(!link.hasService);
        assert(mock.acquireCalls == 0);

        mock.providerAvailable = 1;
        mock.serviceAvailable = false;
        link.Open(&host);
        assert(!link.hasService);
        assert(mock.acquireCalls == 0);

        // Simulated legacy fallback function pointer
        MockFallback::calls = 0;
        link.send = &MockFallback::Send;
        assert(link.Connected());
        int key = 1;
        link.policy.slots[0].list = &key;
        link.Publish();
        assert(link.active);
        assert(MockFallback::calls == 1);
        link.Close();
        assert(MockFallback::calls == 2);
        assert(MockFallback::last.slots[0].list == nullptr);
        assert(!link.Connected());
    }

    // 3. NativePerformance SwingReady + StageFrameCap unlock integration
    {
        MockSwingHost mock;
        const GakuHostApi host = mock.Api();
        SwingPolicyLinkTest::Run(mock, host);
    }

    std::puts("SwingPolicyLink: service v1, mapping, dedup, lease lifecycle, fallback, FrameCap OK");
    return 0;
}

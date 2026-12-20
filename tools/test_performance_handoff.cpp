#include "../src/PerformanceHandoff.hpp"
#include <cassert>
#include <cstdio>
using namespace PerformanceHandoff;
static unsigned calls, last, available;
static uint32_t Release(uint32_t mask) {
    ++calls;
    last = mask;
    return available & mask;
}
struct Host {
    void* hostContext{};
    int (*queryService)(void*, const char*, int, size_t, Service*);
};
int main() {
    assert(!Valid(0) && !Valid(4) && Valid(All));
    Host host{};
    Service service{};
    assert(!Query(host, Stage, service));
    host.queryService = [](void*,const char*,int,size_t,Service* out) {
        *out = {1, sizeof(Service), Release};
        return 0;
    };
    assert(Query(host, Motion, service));
    Claim motion;
    assert(!motion.Acquire(All, service.release));
    available = Pose;
    assert(!motion.Acquire(All, Release) && motion.held == Pose);
    available = All;
    assert(motion.Acquire(All, Release) && last == Camera);
    for (int i=0;i<174;++i) assert(motion.Acquire(All, Release));
    assert(calls == 3);
    motion.held &= ~Camera;
    assert(motion.Acquire(Pose, Release) && calls == 3);
    assert(motion.Acquire(All, Release) && last == Camera && calls == 4);
    assert(motion.Acquire(0, Release) && !motion.held);
    assert(motion.Acquire(Pose, Release) && last == Pose && calls == 5);
    puts("performance handoff passed");
}

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string_view>
#include "../src/StageCameraSpotlights.hpp"
#include "../src/StageHeadLightConstraint.hpp"

namespace GakuStage {
struct DirectHeadLightTest {
    using Vec = StageCameraSpotlights::Vec;
    using Quat = StageCameraSpotlights::Quat;
    struct Transform {
        Vec position{};
        Quat rotation{0,0,0,1};
        int writes{};
    };
    struct Lamp {
        Transform pose;
        void* anchor{};
        Vec offset{0,-.2f,0};
        float distance{10};
        bool active{true}, camera{}, enabled{true}, missingTransform{};
    };

    UnityIl2CppBridge il;
    StageCameraSpotlights lights;
    Transform actors[3], virtualHeads[3];
    std::array<void*,3> heads{&actors[0], &actors[1], &actors[2]};
    Lamp lamps[3];

    static void* Id(const char* name) { return const_cast<char*>(name); }
    static void* Invoke(void* method, void* obj, void** args, void**) {
        assert(obj);
        const std::string_view key(static_cast<char*>(method));
        if (key == "enabled") return &static_cast<Lamp*>(obj)->enabled;
        if (key == "transform") {
            auto& lamp = *static_cast<Lamp*>(obj);
            return lamp.missingTransform ? nullptr : &lamp.pose;
        }
        auto& tr = *static_cast<Transform*>(obj);
        if (key == "position") return &tr.position;
        if (key == "rotation") return &tr.rotation;
        assert(key == "setPosition" && args && args[0]);
        std::memcpy(tr.position.data(), args[0], sizeof(Vec));
        ++tr.writes;
        return nullptr;
    }
    static void ReadField(void* obj, void* field, void* out) {
        const auto& lamp = *static_cast<Lamp*>(obj);
        const std::string_view key(static_cast<char*>(field));
        if (key == "active") *static_cast<bool*>(out) = lamp.active;
        else if (key == "camera") *static_cast<bool*>(out) = lamp.camera;
        else if (key == "anchor") *static_cast<void**>(out) = lamp.anchor;
        else if (key == "distance") *static_cast<float*>(out) = lamp.distance;
        else if (key == "offset") std::memcpy(out, lamp.offset.data(), sizeof(Vec));
        else assert(false);
    }
    explicit DirectHeadLightTest(size_t count = 1) {
        il.gcTarget = il.objectUnbox = [](void* value) { return value; };
        il.gcFree = [](void*) {};
        il.runtimeInvoke = Invoke;
        lights.readField = ReadField;
        lights.getTransform = Id("transform");
        lights.getPosition = Id("position");
        lights.getRotation = Id("rotation");
        lights.setPosition = Id("setPosition");
        lights.setPose = Id("unexpectedPoseWrite");
        lights.isActive = Id("enabled");
        lights.activeField = Id("active");
        lights.cameraField = Id("camera");
        lights.anchorField = Id("anchor");
        lights.distanceField = Id("distance");
        lights.offsetField = Id("offset");
        for (size_t i = 0; i < heads.size(); ++i) lights.headTargets[i] = &virtualHeads[i];
        for (size_t i = 0; i < count; ++i) {
            lamps[i].anchor = &virtualHeads[0];
            lights.directFixtures.push_back({&lamps[i]});
        }
    }
    void Apply() { lights.ApplyDirect(il, heads); }
    static void Check(const Vec& actual, const Vec& expected) {
        for (size_t i = 0; i < actual.size(); ++i)
            assert(std::abs(actual[i] - expected[i]) < .00005f);
    }

    struct Source { void* transform{}; float weight{1}; };
    struct Constraint {
        Source source;
        int count{1}, writes{}, axes{7};
        bool active{true}, enabled{true}, readable{true};
        float weight{1};
        Vec offset{0,.2f,0};
    };
    static void* InvokeConstraint(void* method, void* obj, void** args, void**) {
        assert(obj);
        auto& pc = *static_cast<Constraint*>(obj);
        const std::string_view key(static_cast<char*>(method));
        if (key == "count") return &pc.count;
        if (key == "active") return &pc.active;
        if (key == "enabled") return &pc.enabled;
        if (key == "weight") return &pc.weight;
        if (key == "axes") return &pc.axes;
        if (key == "offset") return &pc.offset;
        assert(args && args[0] && *static_cast<int*>(args[0]) == 0 && pc.count > 0);
        if (key == "get") return pc.readable ? &pc.source : nullptr;
        assert(key == "set" && args[1]);
        std::memcpy(&pc.source, args[1], sizeof(Source));
        ++pc.writes;
        return nullptr;
    }
    static void HeadConstraint() {
        UnityIl2CppBridge il;
        il.runtimeInvoke = InvokeConstraint;
        il.gcTarget = il.objectUnbox = [](void* v) { return v; };
        il.gcNew = [](void* v, bool) { return v; };
        il.gcFree = [](void*) {};
        Transform first, second, external;
        Constraint pc;
        StageHeadLightConstraint c;
        auto bind = [&]() {
            c.constraint = &pc;
            c.count = Id("count");
            c.get = Id("get");
            c.set = Id("set");
            c.active = Id("active");
            c.enabled = Id("enabled");
            c.weight = Id("weight");
            c.axes = Id("axes");
            c.offset = Id("offset");
        };
        bind();
        assert(!c.Native(il, &first, .2f) && !c.Native(il, nullptr, .2f));
        assert(c.Sync(il, &first, .2f));
        assert(pc.source.transform == &first && pc.source.weight == 1 && pc.writes == 1);
        assert(!c.Native(il, &first, .2f));
        assert(c.Sync(il, &first, .2f) && pc.writes == 1);
        assert(c.Sync(il, &second, .2f));
        assert(pc.source.transform == &second && pc.source.weight == 1);
        c.Sync(il, nullptr, .2f);
        assert(!pc.source.transform && pc.source.weight == 1 && !c.replacement);
        assert(c.Sync(il, &first, .2f));
        c.Reset(il);
        assert(!pc.source.transform && !c.constraint && !c.replacement);

        // A different owner changed the source while Stage was following the head.
        bind();
        assert(c.Sync(il, &first, .2f));
        pc.source.transform = &external;
        const int writes = pc.writes;
        assert(!c.Native(il, &first, .2f) && c.Native(il, &external, .2f));
        assert(!c.Sync(il, &second, .2f));
        c.Reset(il);
        assert(pc.source.transform == &external && pc.writes == writes && !c.replacement);

        auto reject = [&](auto invalidate) {
            pc = Constraint{};
            bind();
            invalidate(pc);
            auto* original = pc.source.transform;
            assert(!c.Sync(il, &first, .2f));
            c.Reset(il);
            assert(pc.writes == 0 && pc.source.transform == original && !c.replacement);
        };
        reject([&](Constraint& p) { p.source.transform = &external; });
        auto rejectBoth = [&](auto invalidate) {
            reject(invalidate);
            bind();
            pc.source.transform = &first;
            assert(!c.Native(il, &first, .2f));
            c.Reset(il);
            assert(!pc.writes && pc.source.transform == &first);
        };
        rejectBoth([](Constraint& p) { p.count = 0; });
        rejectBoth([](Constraint& p) { p.count = 2; });
        rejectBoth([](Constraint& p) { p.active = false; });
        rejectBoth([](Constraint& p) { p.enabled = false; });
        rejectBoth([](Constraint& p) { p.weight = .5f; });
        rejectBoth([](Constraint& p) { p.source.weight = .5f; });
        rejectBoth([](Constraint& p) { p.axes = 5; });
        rejectBoth([](Constraint& p) { p.offset[0] = .1f; });
        rejectBoth([](Constraint& p) { p.offset[1] = 0; });
        rejectBoth([](Constraint& p) { p.offset[2] = NAN; });
        rejectBoth([](Constraint& p) { p.readable = false; });

        pc = Constraint{};
        pc.source.transform = &first;
        bind();
        assert(c.Native(il, &first, .2f) && !c.Bound());
        assert(!c.Native(il, &second, .2f) && !c.Native(il, &first, NAN));
        assert(!c.Sync(il, &first, .2f) && !c.Bound());
        c.set = nullptr;
        assert(c.Native(il, &first, .2f));
        c.Reset(il);
        assert(pc.source.transform == &first && pc.writes == 0);
    }

    static void NativeHandoff() {
        DirectHeadLightTest t(3);
        auto& a = t.lamps[0];
        auto& b = t.lamps[1];
        auto& point = t.lamps[2];
        b.anchor = &t.virtualHeads[1];
        point.anchor = &t.virtualHeads[2];
        point.distance = 0;
        t.actors[2].position = {2,3,4};
        const Vec parked{7,8,9}, native{4,5,6};
        a.pose.position = parked;
        b.pose.position = native;
        auto apply = [&](unsigned mask) { t.lights.Apply(t.il, nullptr, t.heads, 0., mask); };
        apply(6u);
        Check(a.pose.position, {0,0,-10});
        Check(b.pose.position, native);
        Check(point.pose.position, t.actors[2].position);
        assert(a.pose.writes == 1 && b.pose.writes == 0 && point.pose.writes == 1);
        assert(t.lights.DirectNativeSkips() == 1 && t.lights.DirectManualWrites() == 2);

        // The first camera pass corrected A. Native ownership arrives before
        // the second, while the position still equals Stage's last write.
        apply(7u);
        assert(!t.lights.directFixtures[0].leased && a.pose.writes == 1);
        Check(a.pose.position, {0,0,-10});
        a.pose.position = native;
        b.camera = true;
        apply(7u);
        Check(a.pose.position, native);
        assert(t.lights.DirectNativeSkips() == 4 && t.lights.DirectManualWrites() == 2);

        // After a lost native binding, take a fresh baseline. No old parked
        // transform may be restored when the slot is cleared.
        apply(0u);
        Check(a.pose.position, {0,0,-10});
        t.heads[0] = nullptr;
        apply(7u);
        Check(a.pose.position, native);
        assert(a.pose.writes == 3 && b.pose.writes == 0);
        assert(t.lights.DirectNativeSkips() == 4 && t.lights.DirectManualWrites() == 3);
        t.lights.Reset(t.il);
        assert(t.lights.DirectNativeSkips() == 0 && t.lights.DirectManualWrites() == 0);
    }

    static void RecordedTrio() {
        // Independent observations from all016-58807-spots.json, C/L/R in probe order.
        for (auto path : {L"RealLight/Spot Light_C", L"RealLight/Spot Light_L", L"RealLight/Spot Light_R"}) {
            int matches = 0;
            for (auto& row : StageCameraSpotlights::directBindings)
                if (row.timeline == "tln_live_all-016-stage-performance.bundle" && row.path == path) ++matches;
            assert(matches == 1);
        }
        DirectHeadLightTest t(3);
        t.actors[0].position = {1.807105f,3.396483f,-1.356230f};
        const Vec parked[]{{.054828f,7.411448f,7.005409f},
                           {4.978865f,10.071893f,2.476914f}, {-4.869211f,10.071893f,2.476914f}};
        const Vec following[]{{1.807105f,8.396482f,7.304024f},
                              {6.731143f,11.056929f,2.775528f}, {-3.116933f,11.056929f,2.775528f}};
        const Quat aim[]{{0,.965926f,-.258819f,0}, {-.178606f,.821394f,-.383022f,-.383022f},
                         {.178606f,.821394f,-.383022f,.383022f}};
        for (int i = 0; i < 3; ++i) t.lamps[i].pose.rotation = aim[i];
        for (int frame = 129983; frame < 130283; ++frame) {
            const bool aligned = frame == 130005 || frame == 130026 || frame == 130034 ||
                                 frame == 130203 || frame == 130206 || frame == 130214 || frame == 130280;
            for (int i = 0; i < 3; ++i) t.lamps[i].pose.position = aligned ? following[i] : parked[i];
            t.Apply();
            t.Apply(); // A second call in the same frame must leave a settled light alone.
            for (int i = 0; i < 3; ++i) {
                Check(t.lamps[i].pose.position, following[i]);
                assert(t.lamps[i].pose.rotation == aim[i]);
            }
        }
        for (const auto& lamp : t.lamps) assert(lamp.pose.writes == 293);
        assert(t.lights.DirectManualWrites() == 3u*293u && !t.lights.DirectNativeSkips());
        t.lights.Reset(t.il);
        for (int i = 0; i < 3; ++i) Check(t.lamps[i].pose.position, parked[i]);
    }

    static void RetargetAndRelease() {
        DirectHeadLightTest t;
        auto& lamp = t.lamps[0];
        t.actors[1].position = {1,2,3};
        t.actors[2].position = {-2,4,8};
        lamp.anchor = &t.virtualHeads[1];
        lamp.distance = 0;
        lamp.offset = {-.5f,.3f,.25f};
        lamp.pose.rotation = {}; // A point light at zero distance needs no aiming data.
        t.Apply();
        Check(lamp.pose.position, {.5f,2.5f,3.25f});
        lamp.anchor = &t.virtualHeads[2];
        lamp.pose.rotation = {0,0,0,1};
        lamp.distance = 2;
        t.Apply();
        Check(lamp.pose.position, {-2.5f,4.5f,6.25f});
        lamp.pose.rotation = {0,.70710678f,0,.70710678f};
        t.actors[2].position[0] += 1;
        t.Apply();
        Check(lamp.pose.position, {-3.5f,4.5f,8.25f});
        const Vec newer{11,12,13};
        lamp.pose.position = newer;
        t.Apply();
        Check(lamp.pose.position, {-3.5f,4.5f,8.25f});
        t.heads[2] = nullptr;
        t.Apply();
        Check(lamp.pose.position, newer);
        t.heads[2] = &t.actors[2];
        t.Apply();
        lamp.pose.position = {21,22,23};
        const int writes = lamp.pose.writes;
        t.lights.Reset(t.il);
        Check(lamp.pose.position, {21,22,23});
        assert(lamp.pose.writes == writes);
    }

    static void InvalidInputs() {
        auto reject = [](auto invalidate) {
            DirectHeadLightTest t;
            auto& lamp = t.lamps[0];
            const Vec original{4,5,6};
            lamp.pose.position = original;
            t.Apply();
            Check(lamp.pose.position, {0,0,-10});
            invalidate(t, lamp);
            t.Apply();
            t.Apply();
            Check(lamp.pose.position, original);
            assert(lamp.pose.writes == 2 && !t.lights.directFixtures[0].leased);
        };
        reject([](auto&, Lamp& l) { l.camera = true; });
        reject([](auto&, Lamp& l) { l.active = false; });
        reject([](auto&, Lamp& l) { l.enabled = false; });
        reject([](auto&, Lamp& l) { l.anchor = nullptr; });
        reject([](auto& t, Lamp& l) { l.anchor = &t.actors[0]; });
        reject([](auto& t, Lamp&) { t.heads = {}; });
        reject([](auto& t, Lamp&) { t.actors[0].position[0] = NAN; });
        reject([](auto&, Lamp& l) { l.offset[1] = INFINITY; });
        reject([](auto&, Lamp& l) { l.pose.rotation[2] = NAN; });
        reject([](auto&, Lamp& l) { l.pose.rotation = {}; });
        reject([](auto&, Lamp& l) { l.pose.rotation[3] = 2; });
        reject([](auto&, Lamp& l) { l.distance = -1; });
        reject([](auto&, Lamp& l) { l.distance = INFINITY; });
        reject([](auto&, Lamp& l) { l.distance = NAN; });

        for (bool lostComponent : {false, true}) {
            DirectHeadLightTest t;
            t.Apply();
            auto& fixture = t.lights.directFixtures[0];
            assert(fixture.leased);
            if (lostComponent) fixture.component = nullptr;
            else t.lamps[0].missingTransform = true;
            t.Apply();
            assert(!fixture.leased && t.lamps[0].pose.writes == 1);
        }
    }
};
}

int main() {
    using Test = GakuStage::DirectHeadLightTest;
    Test::HeadConstraint();
    Test::NativeHandoff();
    Test::RecordedTrio();
    Test::RetargetAndRelease();
    Test::InvalidInputs();
    std::puts("PASS head constraint, direct lights, 300 recorded frames, slot changes, release and invalid input");
}

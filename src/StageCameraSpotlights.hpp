#pragma once

#include "PhotographyLighting.hpp"
#include <cstdint>
#include <span>

namespace GakuStage {

class StageCameraSpotlights {
    friend struct DirectHeadLightTest;
    using Vec = std::array<float, 3>;
    using Quat = std::array<float, 4>;
    using Window = std::array<double, 2>;
    struct CueBinding {
        std::wstring_view path;
        std::span<const Window> windows;
    };
    inline static constexpr Window cut45[]{{106.4, 110.3}};
    inline static constexpr Window cut54[]{{120.18333333333334, 120.63333333333334}};
    inline static constexpr Window cut55[]{{128.86666666666667, 130.98333333333332}};
    inline static constexpr Window stageTama[]{{108.36666666666666, 110.3}, {111.4, 112.48333333333332},
        {129.81666666666666, 133.63333333333335}, {140.96666666666667, 146.63333333333333}};
    inline static constexpr CueBinding directLightCues[]{
        {L"RealLight/Stgage/Point Light_Stage_cut-45", cut45},
        {L"RealLight/Stgage/Point Light_Stage_cut-54-00", cut54},
        {L"RealLight/Stgage/Point Light_Stage_cut-54-01", cut54},
        {L"RealLight/Stgage/Point Light_Chara_cut-55", cut55},
        {L"RealLight/Stgage/Point Light_Stage_tama", stageTama}};
    struct Fixture {
        void* component{};
        const CueBinding* cue{};
        Vec originalPosition{}, writtenPosition{};
        Quat originalRotation{}, writtenRotation{};
        bool leased{};
    };
    std::vector<Fixture> fixtures;
    void* virtualHead{};
    struct DirectBinding { std::string_view timeline; std::wstring_view path; };
    static constexpr DirectBinding directBindings[]{
#include "StageDirectHeadLights.inl"
    };
    struct DirectFixture {
        void* component{};
        Vec original{}, written{};
        bool leased{};
    };
    std::array<void*,3> headTargets{};
    std::vector<DirectFixture> directFixtures;
    uint64_t directNativeSkips{}, directManualWrites{};
    void *setPosition{}, *isActive{};
    void ApplyDirect(UnityIl2CppBridge& il, const std::array<void*,3>& heads, unsigned nativeHeadMask = 0) {
        const Vec invalid{NAN,NAN,NAN};
        std::array<Vec,3> pivots{};
        std::array<bool,3> sampled{};
        for (auto& lamp : directFixtures) {
            auto* component = il.gcTarget(lamp.component);
            auto* transform = component ? il.Invoke(getTransform,component) : nullptr;
            if (!transform) { lamp.leased=false; continue; }
            auto actual = il.ReadValue<Vec>(getPosition,transform,invalid);
            const bool ours = lamp.leased && lamp.written == actual;
            bool native = false;
            const auto update = [&]() {
                if (!heads[0] && !heads[1] && !heads[2]) return false;
                bool active=false, camera=false;
                readField(component,activeField,&active);
                readField(component,cameraField,&camera);
                if (!active || camera || !il.ReadBool(isActive,component)) return false;
                float distance=NAN;
                readField(component,distanceField,&distance);
                if (!std::isfinite(distance) || distance < 0.f) return false;
                void* anchor=nullptr;
                readField(component,anchorField,&anchor);
                if (!anchor) return false;
                for (size_t i=0;i<heads.size();++i) {
                    if (!heads[i] || !headTargets[i] || il.gcTarget(headTargets[i]) != anchor) continue;
                    if (distance > 0.f && (nativeHeadMask & (1u << i))) {
                        // Hand off in place. Restoring the old parked position here
                        // would overwrite a native pose that matches our last write.
                        native = true;
                        ++directNativeSkips;
                        return false;
                    }
                    if (!sampled[i]) {
                        pivots[i] = il.ReadValue<Vec>(getPosition,heads[i],invalid);
                        sampled[i] = true;
                    }
                    Vec offset=invalid;
                    readField(component,offsetField,offset.data());
                    // The virtual Head can return to its constraint rest pose after
                    // timeline evaluation. Use the displayed head and the mixer's
                    // current world aim. Only the light's position is ours to change.
                    Quat rotation{0.f,0.f,0.f,1.f};
                    if (distance > 0.f) {
                        rotation=il.ReadValue<Quat>(getRotation,transform,{NAN,NAN,NAN,NAN});
                        float norm=0.f;
                        for (float v : rotation) norm+=v*v;
                        if (!std::isfinite(norm) || std::abs(norm-1.f)>.001f) return false;
                    }
                    auto desired = FromAnchor(pivots[i],offset,distance,rotation);
                    const auto delta=std::hypot(desired[0]-actual[0],desired[1]-actual[1],desired[2]-actual[2]);
                    if (!std::isfinite(delta)) return false;
                    if (delta <= .0001f) return ours;
                    void* args[]{desired.data()};
                    if (!il.InvokeSetter(setPosition,transform,args)) return false;
                    ++directManualWrites;
                    if (!ours) lamp.original=actual;
                    lamp.written=il.ReadValue<Vec>(getPosition,transform,invalid);
                    return true;
                }
                return false;
            };
            lamp.leased=update();
            if (ours && !lamp.leased && !native) {
                void* args[]{lamp.original.data()};
                il.InvokeSetter(setPosition,transform,args);
            }
        }
    }
    bool constrainedTrio{};
    struct Link {
        void *target{}, *constraint{};
        int roots{};
        bool sampled{}, valid{};
        Vec center{};
    };
    struct WeightedRoot { void* transform{}; float weight{}; };
    std::array<void*,3> rootTargets{};
    void *sourceCount{}, *getSource{};
    bool SampleGroup(UnityIl2CppBridge& il, Link& link, void* pc, const std::array<void*,3>& heads) {
        if (link.sampled) return link.valid;
        link.sampled=true;
        link.valid=false;
        if (!getSource || !sourceCount || il.ReadValue<int>(sourceCount,pc,-1)!=link.roots) return false;
        Vec sum{};
        float total=0;
        for (int i=0;i<link.roots;++i) {
            void* args[]{&i};
            const auto source=il.ReadValue<WeightedRoot>(getSource,pc,{},args);
            if (!source.transform || !rootTargets[i] || source.transform!=il.gcTarget(rootTargets[i]) ||
                !std::isfinite(source.weight) || source.weight<0 || source.weight>1) return false;
            if (!source.weight) continue;
            if (!heads[i]) return false;
            const auto root=il.ReadValue<Vec>(getPosition,source.transform,{NAN,NAN,NAN});
            for (size_t axis=0;axis<3;++axis) sum[axis]+=source.weight*root[axis];
            total+=source.weight;
        }
        if (!(total>0)) return false;
        for (size_t axis=0;axis<3;++axis) {
            link.center[axis]=sum[axis]/total;
            if (!std::isfinite(link.center[axis])) return false;
        }
        link.valid=true;
        return true;
    }
    std::vector<Link> controllers;
    void *getWeight{}, *getActive{}, *getEnabled{}, *getOffset{};
    bool cameraCues{};
    static bool ControllerTimeline(std::string_view timeline) {
        for (auto binding : controllerBindings) if (binding.timeline == timeline) return true;
        return false;
    }
    struct ControllerBinding {std::string_view timeline; std::wstring_view path, target; int roots;};
    static constexpr ControllerBinding controllerBindings[]{
#include "StageHeadLightBindings.inl"
#include "StageGroupLightBindings.inl"
    };
    bool Following(UnityIl2CppBridge& il, void* c) const {
        return c && il.ReadBool(getActive,c) && il.ReadBool(getEnabled,c) &&
               il.ReadValue<float>(getWeight,c,0.f)==1.f;
    }
    static Vec FromAnchor(Vec head, const Vec& offset, float distance, const Quat& rotation, bool headTarget=true) {
        const auto [x,y,z,w] = rotation;
        const Vec forward{2.f*(x*z+w*y),2.f*(y*z-w*x),1.f-2.f*(x*x+y*y)};
        if (headTarget) head[1] += .2f;
        for (size_t k=0;k<3;++k) head[k]+=offset[k]-distance*forward[k];
        return head;
    }
    // shro-002 Light/Recorded: SL_Controller position constraint is fully
    // weighted only between these keys. All 377 C/L/R clips use distance 10,
    // with -0.2 Y cancelling the virtual head's +0.2 attachment offset.
    static bool FollowHead(double time) {
        return time >= 320./60. && time <= 11159./60.;
    }
    static Vec HeadLightPosition(const Vec& head, const Quat& rotation) {
        const auto [x,y,z,w] = rotation;
        return {head[0]-20.f*(x*z+w*y), head[1]-20.f*(y*z-w*x),
                head[2]-10.f*(1.f-2.f*(x*x+y*y))};
    }
    void (*readField)(void*, void*, void*){};
    void *activeField{}, *cameraField{}, *anchorField{}, *yawField{}, *pitchField{}, *rollField{},
         *distanceField{}, *offsetField{};
    void *getTransform{}, *getPosition{}, *getRotation{}, *getForward{}, *getParent{}, *setPose{}, *euler{};

    std::wstring Path(UnityIl2CppBridge& il, void* transform) const {
        std::wstring path;
        for (int depth = 0; transform && depth < 16; ++depth) {
            auto* go = il.Invoke(il.mComponentGetGo, transform);
            const auto name = go ? LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, go)) : L"";
            if (name.empty()) return {};
            path = path.empty() ? name : name + L"/" + path;
            transform = il.Invoke(getParent, transform);
        }
        return transform ? std::wstring{} : path;
    }

    void Write(UnityIl2CppBridge& il, void* transform, Vec position, Quat rotation) const {
        void* args[]{position.data(), rotation.data()};
        il.InvokeSetter(setPose, transform, args);
    }

    void Restore(UnityIl2CppBridge& il, Fixture& fixture, void* transform) const {
        if (fixture.leased && transform &&
            il.ReadValue<Vec>(getPosition, transform) == fixture.writtenPosition &&
            il.ReadValue<Quat>(getRotation, transform) == fixture.writtenRotation)
            Write(il, transform, fixture.originalPosition, fixture.originalRotation);
        fixture.leased = false;
    }

public:
    static bool Supports(std::string_view timeline) {
        constexpr std::array timelines{"tln_live_shro-002-stage-performance.bundle", "tln_live_all-007-stage-performance.bundle",
            "tln_live_all-008-stage-performance.bundle", "tln_live_all-017-stage-performance.bundle",
            "tln_live_amao-001-stage-performance.bundle", "tln_live_fktn-002-stage-performance.bundle",
            "tln_live_hmsz-001-stage-performance.bundle", "tln_live_hmsz-002-stage-performance.bundle",
            "tln_live_hume-001-stage-performance.bundle", "tln_live_hume-002-stage-performance.bundle",
            "tln_live_kcna-002-stage-performance.bundle"};
        return std::find(timelines.begin(), timelines.end(), timeline) != timelines.end();
    }
    bool Bound() const { return !fixtures.empty() || !directFixtures.empty(); }
    // Per-scene counts of individual lamp decisions across both camera callbacks.
    uint64_t DirectNativeSkips() const { return directNativeSkips; }
    uint64_t DirectManualWrites() const { return directManualWrites; }

    void Bind(UnityIl2CppBridge& il, int scene, std::string_view timeline) {
        cameraCues = Supports(timeline);
        const bool inspectController = ControllerTimeline(timeline);
        const bool group=std::any_of(std::begin(controllerBindings),std::end(controllerBindings),
            [&](const auto& item){return item.timeline==timeline && item.roots;});
        const bool direct = std::any_of(std::begin(directBindings),std::end(directBindings),
            [&](const auto& item) { return item.timeline == timeline; });
        if (!cameraCues && !inspectController && !direct) return;
        auto* klass = il.FindClass("Campus.Common", "CampusTransformAnchor");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* component = il.FindClass("UnityEngine", "Component");
        auto* quaternion = il.FindClass("UnityEngine", "Quaternion");
        auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
        if (!klass || !transform || !component || !quaternion || !assembly) return;
        auto field = reinterpret_cast<void*(*)(void*, const char*)>(
            GetProcAddress(assembly, "il2cpp_class_get_field_from_name"));
        readField = reinterpret_cast<decltype(readField)>(GetProcAddress(assembly, "il2cpp_field_get_value"));
        if (!field || !readField) return;
        activeField = field(klass, "anchorActive");
        cameraField = field(klass, "useCamera");
        anchorField = field(klass, "anchor");
        yawField = field(klass, "yaw");
        pitchField = field(klass, "pitch");
        rollField = field(klass, "roll");
        distanceField = field(klass, "distance");
        offsetField = field(klass, "anchorOffset");
        euler = il.FindMethodWithParams(quaternion, "Euler", 1, "Vector3");
        getTransform = il.classGetMethod(component, "get_transform", 0);
        getPosition = il.classGetMethod(transform, "get_position", 0);
        getRotation = il.classGetMethod(transform, "get_rotation", 0);
        getForward = il.classGetMethod(transform, "get_forward", 0);
        getParent = il.classGetMethod(transform, "get_parent", 0);
        setPose = il.classGetMethod(transform, "SetPositionAndRotation", 2);
        if (!activeField || !cameraField || !anchorField || !yawField || !pitchField || !rollField ||
            !distanceField || !offsetField || !euler || !getTransform || !getPosition ||
            !getRotation || !getForward || !getParent || !setPose) return;
        const bool special = timeline == "tln_live_hmsz-001-stage-performance.bundle";
        PhotographyLighting::VisitSceneComponents(il, transform, scene, [&](void* value, void* go) {
            const auto name=LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, go));
            if (group && name.starts_with(L"VirtualActor_") && !il.Invoke(getParent,value)) {
                constexpr std::array roots{L"VirtualActor_00",L"VirtualActor_01",L"VirtualActor_02"};
                for (size_t i=0;i<roots.size();++i)
                    if (!rootTargets[i] && name==roots[i]) rootTargets[i]=il.gcNew(value,false);
            }
            if (name != L"Head") return;
            constexpr std::array paths{L"VirtualActor_00/Head",L"VirtualActor_01/Head",L"VirtualActor_02/Head"};
            const auto path=Path(il,value);
            for (size_t i=0;i<paths.size();++i)
                if (!headTargets[i] && path==paths[i]) headTargets[i]=il.gcNew(value,false);
        });
        virtualHead=headTargets[0];
        if (direct) {
            setPosition=il.classGetMethod(transform,"set_position",1);
            auto* behaviour=il.FindClass("UnityEngine","Behaviour");
            isActive=behaviour ? il.classGetMethod(behaviour,"get_isActiveAndEnabled",0) : nullptr;
            if (setPosition && isActive)
                PhotographyLighting::VisitSceneComponents(il,klass,scene,[&](void* value,void*){
                    const auto path=Path(il,il.Invoke(getTransform,value));
                    for (const auto& item : directBindings) if (item.timeline==timeline && item.path==path) {
                        if (auto* h=il.gcNew(value,false)) directFixtures.push_back({h});
                        break;
                    }
                });
        }
        if (!virtualHead || (!cameraCues && !inspectController)) return;
        constrainedTrio = timeline == "tln_live_shro-002-stage-performance.bundle";
        if (constrainedTrio) {
            auto* light = il.FindClass("UnityEngine", "Light");
            if (!light) return;
            PhotographyLighting::VisitSceneComponents(il, light, scene, [&](void* value, void*) {
                const auto path = Path(il, il.Invoke(getTransform, value));
                if (path == L"RealLight/Spot Light_C" || path == L"RealLight/Spot Light_L" ||
                    path == L"RealLight/Spot Light_R")
                    if (auto* handle = il.gcNew(value, false)) fixtures.push_back({handle});
            });
            return;
        }
        if (inspectController) {
            auto* pc = il.FindClass("UnityEngine.Animations", "PositionConstraint");
            if (pc) {
                if (group) {
                    auto* source=il.FindClass("UnityEngine.Animations","ConstraintSource");
                    auto size=reinterpret_cast<int32_t(*)(void*,uint32_t*)>(GetProcAddress(assembly,"il2cpp_class_value_size"));
                    uint32_t alignment=0;
                    if (source && size && size(source,&alignment)==sizeof(WeightedRoot) && alignment==alignof(WeightedRoot)) {
                        sourceCount=il.classGetMethod(pc,"get_sourceCount",0);
                        getSource=il.FindMethodWithParams(pc,"GetSource",1,"Int32");
                    }
                }
                getWeight=il.classGetMethod(pc,"get_weight",0);
                getActive=il.classGetMethod(pc,"get_constraintActive",0);
                getEnabled=il.classGetMethod(pc,"get_enabled",0);
                getOffset=il.classGetMethod(pc,"get_translationOffset",0);
                if (getWeight && getActive && getEnabled && getOffset)
                    PhotographyLighting::VisitSceneComponents(il,pc,scene,[&](void* value,void*){
                        auto* tr=il.Invoke(getTransform,value);
                        const auto path=Path(il,tr);
                        for(const auto& b:controllerBindings) if(b.timeline==timeline && b.target==path) {
                            auto* target=il.gcNew(tr,false);
                            if(!target) break;
                            if(auto* pin=il.gcNew(value,false)) controllers.push_back({target,pin,b.roots});
                            else il.gcFree(target);
                            break;
                        }
                    });
            }
        }
        constexpr std::array cutNames{L"SpotLight_Chara_cut-51", L"SpotLight_Chara_cut-56",
            L"SpotLight_Chara_cut-57", L"SpotLight_Chara_cut-59", L"SpotLight_Chara_cut-61",
            L"SpotLight_Chara_cut-63", L"SpotLight_Chara_cut-68", L"SpotLight_Chara_cut-71_01",
            L"SpotLight_Chara_cut-78"};
        PhotographyLighting::VisitSceneComponents(il, klass, scene, [&](void* value, void*) {
            const auto path = Path(il, il.Invoke(getTransform, value));
            const bool trio = path == L"RealLight/Spot Light_C" || path == L"RealLight/Spot Light_L" ||
                              path == L"RealLight/Spot Light_R";
            const bool additional = timeline == "tln_live_all-007-stage-performance.bundle" &&
                                    path == L"RealLight/RealLight_Actor/Spot Light_a";
            constexpr std::wstring_view cutPrefix = L"RealLight/RealLight_CH/";
            const bool cut = special && path.starts_with(cutPrefix) &&
                std::find(cutNames.begin(), cutNames.end(), std::wstring_view(path).substr(cutPrefix.size())) != cutNames.end();
            const bool controlled = !controllers.empty() && std::any_of(std::begin(controllerBindings),std::end(controllerBindings),
                [&](const auto& b){return b.timeline==timeline && b.path==path;});
            if ((cameraCues && (trio || additional || cut)) || controlled)
                if (auto* handle = il.gcNew(value, false)) fixtures.push_back({handle});
        });
        if (!special) return;
        auto* lightClass = il.FindClass("UnityEngine", "Light");
        auto* getType = lightClass ? il.classGetMethod(lightClass, "get_type", 0) : nullptr;
        if (!getType) return;
        PhotographyLighting::VisitSceneComponents(il, lightClass, scene, [&](void* value, void*) {
            if (il.ReadValue<int>(getType, value, -1) != 0) return;
            const auto path = Path(il, il.Invoke(getTransform, value));
            for (const auto& cue : directLightCues)
                if (path == cue.path)
                    if (auto* handle = il.gcNew(value, false)) fixtures.push_back({handle, &cue});
        });
    }

    void Apply(UnityIl2CppBridge& il, void* camera, const std::array<void*,3>& heads = {}, double time = -1.,
               unsigned nativeHeadMask = 0) {
        ApplyDirect(il,heads,nativeHeadMask);
        for (auto& link:controllers) link.sampled=false;
        auto* head=heads[0];
        auto* cameraTransform = camera && head && getTransform ? il.Invoke(getTransform, camera) : nullptr;
        const Vec invalid{NAN, NAN, NAN};
        const auto cameraForward = cameraTransform ? il.ReadValue<Vec>(getForward, cameraTransform, invalid) : invalid;
        const auto pivot = cameraTransform ? il.ReadValue<Vec>(getPosition, head, invalid) : invalid;
        const auto cameraYaw = std::atan2(cameraForward[0], cameraForward[2]);
        for (auto& fixture : fixtures) {
            auto* component = fixture.component ? il.gcTarget(fixture.component) : nullptr;
            auto* transform = component ? il.Invoke(getTransform, component) : nullptr;
            if (!transform) continue;
            Restore(il, fixture, transform);
            if (!std::isfinite(cameraYaw) || std::hypot(cameraForward[0], cameraForward[2]) < 0.001f) continue;
            if (constrainedTrio) {
                if (!FollowHead(time)) continue;
                const auto rotation = il.ReadValue<Quat>(getRotation, transform, {NAN,NAN,NAN,NAN});
                const auto position = il.ReadValue<Vec>(getPosition, transform, invalid);
                const auto desired = HeadLightPosition(pivot, rotation);
                const auto delta = std::hypot(desired[0]-position[0], desired[1]-position[1], desired[2]-position[2]);
                if (!std::isfinite(delta) || delta <= 0.0001f) continue;
                Write(il, transform, desired, rotation);
                fixture.originalPosition = position;
                fixture.originalRotation = rotation;
                fixture.writtenPosition = il.ReadValue<Vec>(getPosition, transform);
                fixture.writtenRotation = il.ReadValue<Quat>(getRotation, transform);
                fixture.leased = true;
                continue;
            }
            bool bound = false, usesCamera = false;
            float yaw = NAN, pitch = NAN, roll = NAN, distance = NAN;
            Vec offset = invalid;
            if (fixture.cue) {
                if (std::none_of(fixture.cue->windows.begin(), fixture.cue->windows.end(),
                    [time](const Window& win) { return win[0] <= time && time < win[1]; })) continue;
                // These five native clips share a pose; the native mixer still sets color, intensity and fades.
                yaw = 276.36328125f;
                pitch = 33.89744186f;
                roll = 155.30670166f;
                distance = 2.53912926f;
                offset = {1.01450324f, -0.79123592f, -0.66060162f};
            } else {
                readField(component, activeField, &bound);
                readField(component, cameraField, &usesCamera);
                if (!bound) continue;
                void* anchor = nullptr;
                readField(component, anchorField, &anchor);
                auto link=std::find_if(controllers.begin(),controllers.end(),[&](const auto& l){
                    return anchor && il.gcTarget(l.target)==anchor;
                });
                if (link!=controllers.end()) {
                    auto* pc=il.gcTarget(link->constraint);
                    if(!Following(il,pc)) continue;
                    // Multiple actors drive a weighted world-space root, with no
                    // single-head elevation. Sample current animated weights once per render.
                    if (link->roots && (usesCamera || !SampleGroup(il,*link,pc,heads))) continue;
                    const auto shift=il.ReadValue<Vec>(getOffset,pc,invalid);
                    // The mixer selects the live anchor, offset and distance. Keep
                    // its world rotation and never take over a blended constraint.
                    readField(component,distanceField,&distance);
                    readField(component,offsetField,offset.data());
                    if (!std::isfinite(distance) || distance<0) continue;
                    const auto rotation=il.ReadValue<Quat>(getRotation,transform,{NAN,NAN,NAN,NAN});
                    const auto position=il.ReadValue<Vec>(getPosition,transform,invalid);
                    for(size_t k=0;k<3;++k) offset[k]+=shift[k];
                    const auto desired=FromAnchor(link->roots ? link->center : pivot,offset,distance,rotation,!link->roots);
                    const auto delta=std::hypot(desired[0]-position[0],desired[1]-position[1],desired[2]-position[2]);
                    if (!std::isfinite(delta) || delta<=.0001f) continue;
                    Write(il,transform,desired,rotation);
                    fixture.originalPosition=position;
                    fixture.originalRotation=rotation;
                    fixture.writtenPosition=il.ReadValue<Vec>(getPosition,transform);
                    fixture.writtenRotation=il.ReadValue<Quat>(getRotation,transform);
                    fixture.leased=true;
                    continue;
                }
                if (!cameraCues || !usesCamera || !anchor || anchor != il.gcTarget(virtualHead)) continue;
                readField(component, yawField, &yaw);
                readField(component, pitchField, &pitch);
                readField(component, rollField, &roll);
                readField(component, distanceField, &distance);
                readField(component, offsetField, offset.data());
            }
            const auto position = il.ReadValue<Vec>(getPosition, transform, invalid);
            const auto rotation = il.ReadValue<Quat>(getRotation, transform, {NAN, NAN, NAN, NAN});
            const auto finite = [](const auto& values) {
                return std::all_of(values.begin(), values.end(), [](float v) { return std::isfinite(v); });
            };
            Vec angles{pitch, cameraYaw * 57.29577951f + yaw, roll};
            if (!finite(pivot) || !finite(offset) || !finite(position) || !finite(rotation) ||
                !finite(angles) || !std::isfinite(distance) || distance <= 0.f) continue;
            void* args[]{angles.data()};
            const auto aim = il.ReadValue<Quat>(euler, nullptr, {NAN, NAN, NAN, NAN}, args);
            if (!finite(aim)) continue;
            const auto [x,y,z,w] = aim;
            const Vec forward{2.f*(x*z + w*y), 2.f*(y*z - w*x), 1.f - 2.f*(x*x + y*y)};
            // All audited virtual Head attachments add this native translation offset.
            const Vec target{pivot[0] + offset[0], pivot[1] + 0.2f + offset[1], pivot[2] + offset[2]};
            Write(il, transform, {target[0] - forward[0]*distance, target[1] - forward[1]*distance,
                                  target[2] - forward[2]*distance}, aim);
            fixture.originalPosition = position;
            fixture.originalRotation = rotation;
            fixture.writtenPosition = il.ReadValue<Vec>(getPosition, transform);
            fixture.writtenRotation = il.ReadValue<Quat>(getRotation, transform);
            fixture.leased = true;
        }
    }

    void Reset(UnityIl2CppBridge& il) {
        Apply(il, nullptr);
        for (auto& fixture : fixtures)
            if (fixture.component) il.gcFree(fixture.component);
        fixtures.clear();
        constrainedTrio = cameraCues = false;
        for(auto& link:controllers){ il.gcFree(link.target); il.gcFree(link.constraint); }
        controllers.clear();
        for(auto& h:rootTargets) { if(h) il.gcFree(h); h=nullptr; }
        sourceCount=getSource=nullptr;
        for(auto& lamp:directFixtures) il.gcFree(lamp.component);
        directFixtures.clear();
        directNativeSkips = directManualWrites = 0;
        for(auto& h:headTargets) { if(h) il.gcFree(h); h=nullptr; }
        virtualHead = nullptr;
    }
};

}

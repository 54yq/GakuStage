#pragma once
#include "StageActorRuntime.hpp"
#include <chrono>
#include <optional>

namespace GakuStage {
class StagePhotographyPlayback {
    using Vec = std::array<float, 3>;
    using Quat = std::array<float, 4>;
    static constexpr int maxGraphRoots = 64;
    struct GraphIdentity {
        void* handle{};
        uint32_t version{};
        bool operator==(const GraphIdentity&) const = default;
    };
    struct PlayableTime {
        GraphIdentity identity;
        double time{};
    };
    struct Lease {
        struct BonePose { void* transform{}; Vec position{}; Quat rotation{}; };
        int actor{};
        void* player{};
        void* controller{};
        GraphIdentity graph{};
        int updateMode{-1};
        void* root{};
        void* hips{};
        std::vector<BonePose> pose;
        std::vector<PlayableTime> times;
        int resumeMode{-1};
        bool resumePlaying{}, playPending{};
        std::vector<void*> hair;
        void* readRotation{};
        std::vector<Quat> previous;
        // StageTick and ClockReport share the Stage mutex. A new lease reports
        // zero until its first complete readback, even if it has no hair bones.
        mutable std::optional<uint32_t> cachedHairHash{0u};
        uint32_t HairHash() const {
            if (!cachedHairHash) {
                uint32_t hash=2166136261u;
                for (const auto& q:previous)
                    for (float v:q) hash=(hash^uint32_t(std::lround(v*10000.f)))*16777619u;
                cachedHairHash=hash;
            }
            return *cachedHairHash;
        }
        unsigned frames{}, moving{}, steps{}, warm{};
        double travel{}, peak{}, elapsed{}, stepDegrees{};
        unsigned stepChanges{};
        float hipDrift{};
        unsigned sources{}, jobs{};
        GraphIdentity campus{};
        unsigned directorSteps{}, manualSteps{};
        std::array<Quat,8> beforeDirector{};
        bool directorReady{};
        float directorClock{};
        float directorEndClock{};
        unsigned directorTimedCalls{};
        unsigned directorClockSeeks{};
        float directorRequestedDelta{};
        unsigned directorZeroDelta{};
        size_t directorSlot{};
        bool failed{}, wasPlaying{};
    };
    std::vector<Lease> leases;

    struct Controller {
        UnityIl2CppBridge& il;
        void* object{};
        const actor_parameter_probe::Reflection reflect;
        void* Method(const char* name) const {
            return object && reflect.objectClass ? il.classGetMethod(reflect.objectClass(object), name, 0) : nullptr;
        }
        bool Is(const char* name) const { return il.ReadBool(Method(name), object); }
        bool Call(const char* name) const { return il.InvokeSetter(Method(name), object, nullptr); }
        bool Restore() const {
            if (!Is("IsValid")) return false;
            if (Is("IsPause") && !Call("Resume")) return false;
            // A stopped controller may have been disposed by the Timeline.
            // Replaying or replacing it here would change the photography action.
            return Is("IsPlaying") && !Is("IsPause");
        }
    };

    struct Graph {
        UnityIl2CppBridge& il;
        void* pin{};
        void* klass{};
        GraphIdentity identity{};
        Graph(UnityIl2CppBridge& bridge, void* player,bool director=false) : il(bridge) {
            const auto& reflect=StageActorRuntime::GraphReflection();
            if (!player || !reflect.objectClass || !reflect.getField || !reflect.readField || !il.objectUnbox) return;
            klass = il.FindClass("UnityEngine.Playables", "PlayableGraph");
            auto* getGraph = il.classGetMethod(reflect.objectClass(player), director?"get_playableGraph":"GetPlayableGraph", 0);
            if(!getGraph) return;
            auto* boxed = il.Invoke(getGraph, player);
            if (!boxed || !klass || reflect.objectClass(boxed) != klass) return;
            pin = il.gcNew(boxed, true);
            if (!pin) return;
            boxed = il.gcTarget(pin);
            auto* handleField = reflect.getField(klass, "m_Handle");
            auto* versionField = reflect.getField(klass, "m_Version");
            if (!boxed || !handleField || !versionField ||
                !il.ReadBool(il.classGetMethod(klass, "IsValid", 0), Raw())) return;
            reflect.readField(boxed, handleField, &identity.handle);
            reflect.readField(boxed, versionField, &identity.version);
        }
        ~Graph() { if (pin) il.gcFree(pin); }
        Graph(const Graph&) = delete;
        Graph& operator=(const Graph&) = delete;
        void* Raw() const { return pin ? il.objectUnbox(il.gcTarget(pin)) : nullptr; }
        bool Playing() const {
            return identity.handle && il.ReadBool(il.classGetMethod(klass, "IsPlaying", 0), Raw());
        }
        int UpdateMode() const {
            return identity.handle ? il.ReadValue<int>(il.classGetMethod(klass, "GetTimeUpdateMode", 0), Raw(), -1) : -1;
        }
        template<class Visit>
        void VisitPlayables(Visit visit,bool branchesOnly=false) const {
            if (!identity.handle) return;
            const auto& reflect=StageActorRuntime::GraphReflection();
            auto* type = il.FindClass("UnityEngine.Playables", "PlayableHandle");
            if (!type || !reflect.getField || !reflect.readField || !reflect.objectClass) return;
            auto* getRoot = il.FindMethodWithParams(klass, "GetRootPlayableInternal", 1, "System.Int32");
            auto* getInput = branchesOnly ? nullptr : il.FindMethodWithParams(type, "GetInputHandle", 1, "System.Int32");
            auto* getCount = branchesOnly ? nullptr : il.classGetMethod(type, "GetInputCount", 0);
            auto* valid = il.classGetMethod(type, "IsValid", 0);
            auto* handleField = reflect.getField(type, "m_Handle");
            auto* versionField = reflect.getField(type, "m_Version");
            if (!getRoot || (!branchesOnly && (!getInput || !getCount)) || !valid || !handleField || !versionField) return;
            // The per-frame physics pass visits only the bounded root list.
            // Full save/restore still walks and deduplicates the entire graph.
            std::array<GraphIdentity,maxGraphRoots> roots;
            size_t rootCount=0;
            std::vector<GraphIdentity> seen;
            const auto walk = [&](const auto& next, void* boxed, unsigned depth) -> void {
                if (!boxed || depth > 24 || seen.size() >= 256 || reflect.objectClass(boxed) != type) return;
                auto* pin = il.gcNew(boxed, true);
                if (!pin) return;
                const auto release = [this, pin] { il.gcFree(pin); };
                struct Scope { const decltype(release)& finish; ~Scope() { finish(); } } scope{release};
                boxed = il.gcTarget(pin);
                auto* handle = il.objectUnbox(boxed);
                if (!handle || !il.ReadBool(valid, handle)) return;
                GraphIdentity id{};
                reflect.readField(boxed, handleField, &id.handle);
                reflect.readField(boxed, versionField, &id.version);
                if (!id.handle) return;
                if (branchesOnly) {
                    auto end=roots.begin()+rootCount;
                    if (end==roots.end() || std::find(roots.begin(),end,id)!=end) return;
                    roots[rootCount++]=id;
                } else {
                    if (std::find(seen.begin(),seen.end(),id)!=seen.end()) return;
                    seen.push_back(id);
                }
                visit(type, handle, id);
                // Speed propagates down each playable branch. For sampling
                // the independent Campus root only sibling roots need a hold.
                if(branchesOnly) return;
                const int count = std::clamp(il.ReadValue<int>(getCount, handle), 0, 64);
                for (int i = 0; i < count; ++i) {
                    void* args[]{&i};
                    next(next, il.Invoke(getInput, handle, args), depth + 1);
                }
            };
            const int count = std::clamp(il.ReadValue<int>(il.classGetMethod(klass, "GetRootPlayableCount", 0), Raw()), 0, maxGraphRoots);
            for (int i = 0; i < count; ++i) {
                void* args[]{&i};
                walk(walk, il.Invoke(getRoot, Raw(), args), 0);
            }
        }

        void RememberTimes(std::vector<PlayableTime>& times) const {
            VisitPlayables([&](void* type, void* handle, GraphIdentity id) {
                const auto time = il.ReadValue<double>(il.classGetMethod(type, "GetTime", 0), handle, NAN);
                if (std::isfinite(time)) times.push_back({id, time});
            });
        }

        void RestoreTimes(const std::vector<PlayableTime>& times) const {
            if (times.empty()) return;
            VisitPlayables([&](void* type, void* handle, GraphIdentity id) {
                const auto found = std::find_if(times.begin(), times.end(),
                    [&](const auto& time) { return time.identity == id; });
                if (found == times.end()) return;
                double seconds = found->time;
                void* args[]{&seconds};
                il.InvokeSetter(il.FindMethodWithParams(type, "SetTime", 1, "System.Double"), handle, args);
            });
        }

        // The director has already positioned clips at song time. Pass
        // positive delta to CampusActorAnimationJob, but do not let the
        // other graph branches advance the clip, talk or expression.
        struct SourcePause {
            Graph& graph;
            struct Speed {GraphIdentity id;double value;};
            std::array<Speed,maxGraphRoots> saved;
            size_t savedCount{};
            void *set{}, *valid{};
            unsigned jobs{};
            GraphIdentity campusRoot{};
            bool ready{};
            explicit SourcePause(Graph& g):graph(g){
                auto& il=g.il;
                auto* type=il.FindClass("UnityEngine.Playables","PlayableHandle");
                auto* campus=il.FindClass("ActorAnimation","CampusActorAnimationJob");
                if(!type || !campus) return;
                auto* job=il.classGetMethod(type,"GetJobType",0);
                auto* expected=il.typeGetObject(il.classGetType(campus));
                auto* get=il.classGetMethod(type,"GetSpeed",0);
                set=il.classGetMethod(type,"SetSpeed",1);
                valid=il.classGetMethod(type,"IsValid",0);
                if(!job || !expected || !get || !set || !valid) return;
                bool ok=true;
                g.VisitPlayables([&](void*,void* handle,GraphIdentity id){
                    if(il.Invoke(job,handle)==expected){campusRoot=id;++jobs;return;}
                    const auto speed=il.ReadValue<double>(get,handle,NAN);
                    if(!std::isfinite(speed)){ok=false;return;}
                    if(speed==0) return;
                    double zero=0;
                    void* args[]{&zero};
                    if(il.InvokeSetter(set,handle,args)) saved[savedCount++]={id,speed};
                    else ok=false;
                },true);
                ready=ok && jobs==1;
            }
            ~SourcePause(){
                for(size_t i=0;i<savedCount;++i){
                    auto& item=saved[i];
                    if(!graph.il.ReadBool(valid,&item.id)) continue;
                    void* args[]{&item.value};
                    graph.il.InvokeSetter(set,&item.id,args);
                }
            }
        };
        bool Step(float delta=StageActorRuntime::fixedStep) const {
            auto* evaluate = il.FindMethodWithParams(klass, "Evaluate", 1, "System.Single");
            void* args[]{&delta};
            return identity.handle && evaluate && il.InvokeSetter(evaluate, Raw(), args);
        }

        bool SetMode(int mode) const {
            void* args[]{&mode};
            return Raw() && il.InvokeSetter(il.classGetMethod(klass,"SetTimeUpdateMode",1),Raw(),args)
                && UpdateMode()==mode;
        }
        bool Resume(int updateMode) const {
            auto* raw = Raw();
            if (!identity.handle || !raw) return false;
            if (updateMode >= 0 && UpdateMode() != updateMode) {
                void* args[]{&updateMode};
                if (!il.InvokeSetter(il.classGetMethod(klass, "SetTimeUpdateMode", 1), raw, args) ||
                    UpdateMode() != updateMode) return false;
            }
            return Playing() || (il.InvokeSetter(il.classGetMethod(klass, "Play", 0), raw, nullptr) && Playing());
        }
    };

    static void* GetHips(UnityIl2CppBridge& il, void* root) {
        auto* go = root ? il.Invoke(il.mComponentGetGo, root) : nullptr;
        auto* goClass = il.FindClass("UnityEngine", "GameObject");
        auto* animatorClass = il.FindClass("UnityEngine", "Animator");
        if (!go || !goClass || !animatorClass) return nullptr;
        auto* getAnimator = il.FindMethodWithParams(goClass, "GetComponentInChildren", 1, "System.Type");
        void* args[]{il.typeGetObject(il.classGetType(animatorClass))};
        auto* animator = getAnimator && args[0] ? il.Invoke(getAnimator, go, args) : nullptr;
        auto* getBone = il.FindMethodWithParams(animatorClass, "GetBoneTransform", 1, "HumanBodyBones");
        int hips = 0;
        void* boneArgs[]{&hips};
        auto* bone = animator && getBone ? il.Invoke(getBone, animator, boneArgs) : nullptr;
        return bone != root ? bone : nullptr;
    }

    static void RememberPose(UnityIl2CppBridge& il, void* root, Lease& lease) {
        auto* hips = GetHips(il, root);
        // The Timeline's Move driver is outside the Hips subtree.
        // Restore the original root first, then the Move/Hips hierarchy.
        auto* go = hips ? il.Invoke(il.mComponentGetGo, root) : nullptr;
        auto* goClass = il.FindClass("UnityEngine", "GameObject");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        if (!go || !goClass || !transform) return;
        auto* children = il.FindMethodWithParams(goClass, "GetComponentsInChildren", 2, "System.Type", "Boolean");
        auto* readPos = il.classGetMethod(transform, "get_localPosition", 0);
        auto* readRot = il.classGetMethod(transform, "get_localRotation", 0);
        bool inactive = false;
        void* args[]{il.typeGetObject(il.classGetType(transform)), &inactive};
        auto* objects = children && args[0] ? il.Invoke(children, go, args) : nullptr;
        auto* list = objects ? il.gcNew(objects, true) : nullptr;
        if (!list || !readPos || !readRot) {
            if (list) il.gcFree(list);
            return;
        }
        lease.root = il.gcNew(root, false);
        lease.hips = il.gcNew(hips, false);
        if (lease.root && lease.hips && il.arrayLength(objects) <= 2048) {
            auto** entries = reinterpret_cast<void**>(static_cast<char*>(objects) + 32);
            for (uintptr_t i = 0, count = il.arrayLength(objects); i < count; ++i) {
                auto* bone = entries[i];
                if (!bone) continue;
                const auto pos = il.ReadValue<Vec>(readPos, bone, {NAN, NAN, NAN});
                const auto rot = il.ReadValue<Quat>(readRot, bone, {NAN, NAN, NAN, NAN});
                const float norm = rot[0]*rot[0] + rot[1]*rot[1] + rot[2]*rot[2] + rot[3]*rot[3];
                if (!(norm >= .5f && norm <= 1.5f) ||
                    !std::all_of(pos.begin(), pos.end(), [](float v) { return std::isfinite(v); })) continue;
                if (auto* handle = il.gcNew(bone, false)) lease.pose.push_back({handle, pos, rot});
            }
        }
        il.gcFree(list);
        lease.readRotation=readRot;
        // Hair is sampled for status only. Swing owns every dynamic joint.
        auto* swing=il.FindClass("ActorAnimation","ActorSwingDynamicBone");
        auto* component=il.FindClass("UnityEngine","Component");
        auto* get=component?il.classGetMethod(component,"get_transform",0):nullptr;
        if(!swing || !get) return;
        void* argsHair[]{il.typeGetObject(il.classGetType(swing)),&inactive};
        auto* hair=il.Invoke(children,go,argsHair);
        auto* pin=hair?il.gcNew(hair,true):nullptr;
        if(!pin) return;
        auto** entries=reinterpret_cast<void**>(static_cast<char*>(hair)+32);
        for(uintptr_t i=0;i<il.arrayLength(hair);++i){
            auto label=LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,entries[i]));
            if(label.find(L"Hair")==label.npos) continue;
            if(auto* t=il.Invoke(get,entries[i]))
                if(auto* h=il.gcNew(t,false)) lease.hair.push_back(h);
        }
        lease.previous.resize(lease.hair.size());
        il.gcFree(pin);
    }

    // Restore the photography pose only when returning ownership.
    static bool RestorePose(UnityIl2CppBridge& il, const Lease& lease) {
        auto* root = lease.root ? il.gcTarget(lease.root) : nullptr;
        auto* hips = lease.hips ? il.gcTarget(lease.hips) : nullptr;
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* object = il.FindClass("UnityEngine", "Object");
        if (!root || !hips || !transform || !object || lease.pose.empty()) return false;
        auto* alive = il.FindMethodWithParams(object, "op_Implicit", 1, "UnityEngine.Object");
        void* rootArgs[]{root};
        if (!il.ReadValue<bool>(alive, nullptr, false, rootArgs) || GetHips(il, root) != hips) return false;
        auto* position = il.classGetMethod(transform, "set_localPosition", 1);
        auto* rotation = il.classGetMethod(transform, "set_localRotation", 1);
        if (!position || !rotation) return false;
        bool hipsRestored = false;
        for (const auto& pose : lease.pose) {
            auto* bone = il.gcTarget(pose.transform);
            void* aliveArgs[]{bone};
            if (!bone || !il.ReadValue<bool>(alive, nullptr, false, aliveArgs)) continue;
            auto pos = pose.position;
            auto rot = pose.rotation;
            void* posArgs[]{pos.data()};
            void* rotArgs[]{rot.data()};
            const bool posOk = il.InvokeSetter(position, bone, posArgs);
            const bool rotOk = il.InvokeSetter(rotation, bone, rotArgs);
            if (bone == hips) hipsRestored = posOk && rotOk;
        }
        return hipsRestored;
    }

public:
    // Never disable CampusActorController: OnDisable may dispose the photography graph.
    // Only take ownership of a running automatic clock, not a stopped/manual player.
    // Unity 6000.0.77f1 stops a playing graph on entry to Manual. Returning
    // to GameTime alone leaves it stopped. Only repay our own transition.
    template<class G>
    static bool RestoreClock(G& graph, int manual, int original, bool wasPlaying, bool& playPending) {
        const int current = graph.UpdateMode();
        if (current < 0) return false;
        if (current != manual && !(playPending && current == original)) return true;
        if (original == manual) return true;
        if (current == manual && !graph.SetMode(original)) return false;
        playPending = wasPlaying && !graph.Resume(original);
        return !playPending;
    }

    struct HiddenClock {
        int id{};
        void* player{};
        GraphIdentity identity{};
        int original{-1}, manual{-1};
        bool playPending{};

        template<class G> bool Hold(G& graph, int mode) {
            const int current=graph.UpdateMode();
            if (!graph.identity.handle || mode<0 || current<0 || current==mode || !graph.Playing()) return false;
            identity=graph.identity;
            original=current;
            manual=mode;
            playPending=false;
            return graph.SetMode(mode);
        }
        template<class G> bool Restore(G& graph) {
            if (identity!=graph.identity) return true; // never write to a replacement graph
            return RestoreClock(graph,manual,original,true,playPending);
        }
        bool Capture(UnityIl2CppBridge& il, int actor, void* source) {
            if (!source) return false;
            Graph graph(il,source);
            if (!graph.identity.handle || !(player=il.gcNew(source,false))) return false;
            id=actor;
            if (Hold(graph, StageActorRuntime::ManualMode(il))) return true;
            il.gcFree(player);
            player=nullptr;
            return false;
        }
        bool Release(UnityIl2CppBridge& il) {
            Graph graph(il,il.gcTarget(player));
            if (!Restore(graph)) return false;
            il.gcFree(player);
            player=nullptr;
            return true;
        }
    };
    static std::string DescribeGraph(UnityIl2CppBridge& il, void* player) {
        Graph graph(il, player);
        return " player=" + std::to_string(player != nullptr) +
            " graphValid=" + std::to_string(graph.identity.handle != nullptr) +
            " graphVersion=" + std::to_string(graph.identity.version) +
            " playing=" + std::to_string(graph.Playing()) + " mode=" + std::to_string(graph.UpdateMode());
    }

    static bool IsPlaying(UnityIl2CppBridge& il, void* player) {
        return Graph(il, player).Playing();
    }

    // Read only. SourcePause would change root speeds during a Live probe.
    template<class Clock>
    static float InspectSwingClock(UnityIl2CppBridge& il,void* player,const Clock& clock){
        if(!player || clock.clockOffset<0 || !il.typeGetObject || !il.classGetType) return NAN;
        auto* campus=il.FindClass("ActorAnimation","CampusActorAnimationJob");
        auto* handle=il.FindClass("UnityEngine.Playables","PlayableHandle");
        auto* getJob=handle?il.classGetMethod(handle,"GetJobType",0):nullptr;
        auto* expected=campus?il.typeGetObject(il.classGetType(campus)):nullptr;
        if(!getJob || !expected) return NAN;
        Graph graph(il,player);
        unsigned matches=0;
        float value=NAN;
        graph.VisitPlayables([&](void*,void* root,GraphIdentity){
            if(il.Invoke(getJob,root)!=expected) return;
            ++matches;
            value=clock.Clock(il,root);
        },true);
        return matches==1 ? value : NAN;
    }

    // The caller has positioned the stopped Actor timeline at the exact song
    // sample. Evaluate the graph once with elapsed time instead of invoking
    // the parameterless director evaluation (zero FrameData.deltaTime).
    // A failed invocation may already have run jobs, so never retry it.
    template<class Bound,class Wind>
    std::optional<bool> StepActorDirector(UnityIl2CppBridge& il,void* director,
                                         const Bound& bound,float delta,double seconds,Wind& wind) {
        if(!(delta>0 && delta<=.05f)) return {};
        bool any=false;
        for(size_t i=0;i<bound.size();++i){
            if(!bound[i]) continue;
            any=true;
            if(std::none_of(leases.begin(),leases.end(),[&](const Lease& l){
                return l.actor==bound[i] && l.directorReady && l.directorSlot==i;
            })) return {};
        }
        if(!any) return {};
        Graph graph(il,director,true);
        if(!graph.identity.handle || !graph.Raw()) return {};
        auto* playing=il.classGetMethod(graph.klass,"IsPlaying",0);
        auto* roots=il.classGetMethod(graph.klass,"GetRootPlayableCount",0);
        auto* evaluate=il.FindMethodWithParams(graph.klass,"Evaluate",1,"System.Single");
        if(!playing || !roots || !evaluate || il.ReadValue<bool>(playing,graph.Raw(),true) ||
           il.ReadValue<int>(roots,graph.Raw(),0)!=1) return {};
        // Live starts the three jobs with the song. A photography actor can
        // arrive at 126 s with less than a second of simulation. Rebase only
        // a discontinuous clock, before the native job adds its own delta.
        const float start=static_cast<float>(seconds-double(delta));
        if(!std::isfinite(start) || start<0) return {};
        struct Change { Lease* lease; unsigned char* field; float old; };
        std::array<Change,3> changes{};
        size_t n=0;
        for(auto& l:leases) if(l.directorReady && std::abs(l.directorClock-start)>.00025f){
            auto* field=wind.SeekClockField(il,&l.campus,l.directorClock);
            if(!field || n==changes.size()) return {};
            for(size_t i=0;i<n;++i) if(changes[i].field==field) return {};
            changes[n++]={&l,field,l.directorClock};
        }
        for(size_t i=0;i<n;++i){
            std::memcpy(changes[i].field,&start,sizeof start);
            changes[i].lease->directorClock=start;
            ++changes[i].lease->directorClockSeeks;
        }
        void* args[]{&delta};
        for(auto& l:leases) if(l.directorReady){
            ++l.directorTimedCalls;
            l.directorRequestedDelta=delta;
        }
        if(il.InvokeSetter(evaluate,graph.Raw(),args)) return true;
        for(size_t i=0;i<n;++i){
            auto& c=changes[i];
            if(wind.SeekClockField(il,&c.lease->campus,start)==c.field){
                std::memcpy(c.field,&c.old,sizeof c.old);
                c.lease->directorClock=c.old;
            }
        }
        return false;
    }

    // Only suspend the player's own graph. Never put the stage director,
    // camera or an unselected performer into manual mode.
    unsigned HeldGraphs() const {
        return unsigned(std::count_if(leases.begin(), leases.end(), [](const Lease& l){return l.resumeMode>=0;}));
    }
    void HoldGraphs(UnityIl2CppBridge& il, bool paused, bool drive) {
        for(auto& lease:leases){
            const bool manualRequested=paused || (drive && !lease.failed);
            if(manualRequested == (lease.resumeMode>=0) && !lease.playPending) continue;
            Graph graph(il,il.gcTarget(lease.player));
            if(graph.identity!=lease.graph){lease.resumeMode=-1;lease.playPending=false;continue;}
            int manual=StageActorRuntime::ManualMode(il);
            if(manual<0) continue;
            if(!manualRequested){
                if(RestoreClock(graph,manual,lease.resumeMode,lease.resumePlaying,lease.playPending))
                    lease.resumeMode=-1;
                continue;
            }
            const int current=graph.UpdateMode();
            if(current<0) continue;
            const bool playing=current!=manual && (graph.Playing() || (lease.playPending && current==lease.resumeMode));
            if(current==manual || graph.SetMode(manual)){
                lease.resumeMode=current;
                lease.resumePlaying=playing;
                lease.playPending=false;
            }
        }
    }

    void* WindJobRoot(int actor) {
        for(auto& lease:leases)
            if(lease.actor==actor && !lease.failed && lease.resumeMode>=0 && lease.jobs==1 && lease.campus.handle)
                return &lease.campus;
        return nullptr;
    }

    // Evidence expires after this exact director evaluation. A valid clock
    // alone also exists on a graph which the director did not evaluate.
    template<class Wind,class Bound,class Eligible>
    void PrepareDirector(UnityIl2CppBridge& il,Wind& wind,const Bound& bound,Eligible eligible){
        wind.verifiedEnd={};
        for(auto& l:leases){
            l.directorReady=false;
            l.directorRequestedDelta=0;
            if(l.failed || l.resumeMode<0 || l.jobs!=1 || !l.campus.handle) continue;
            const auto slot=std::find(bound.begin(),bound.end(),l.actor);
            if(slot==bound.end() || !eligible(size_t(slot-bound.begin()))) continue;
            Graph current(il,il.gcTarget(l.player));
            if(current.identity!=l.graph || current.UpdateMode()!=StageActorRuntime::ManualMode(il)) continue;
            const float clock=wind.Clock(il,&l.campus);
            if(!std::isfinite(clock) || clock<=0) continue;
            l.directorSlot=size_t(slot-bound.begin());
            l.directorClock=clock;
            wind.verifiedEnd[l.directorSlot]=clock;
            for(size_t i=0;i<std::min(l.hair.size(),l.beforeDirector.size());++i)
                if(auto* t=il.gcTarget(l.hair[i])) l.beforeDirector[i]=il.ReadValue<Quat>(l.readRotation,t);
                else l.beforeDirector[i]={};
            l.directorReady=true;
        }
    }

    template<class Wind>
    static bool DirectorUpdated(UnityIl2CppBridge& il,Lease& l,Wind& wind){
        // A confirmed timed step already consumed this interval, even if a
        // manager changed after evaluation. Never integrate the interval twice.
        if(!(l.directorRequestedDelta>0) && !wind.CanReuse(l.directorSlot)) return false;
        const float now=wind.Clock(il,&l.campus);
        if(!std::isfinite(now) || now<l.directorClock) return false;
        l.directorEndClock=now;
        if(now>l.directorClock) return true;
        ++l.directorZeroDelta;
        // Animation can change a bone without advancing physics. Never reuse a frozen job.
        return false;
    }

    uint64_t physicsNs{},physicsSamples{};
    template<class Wind,class Bound>
    void SamplePlayers(UnityIl2CppBridge& il,bool drive,bool reset,float dt,void* position,Wind& wind,const Bound& bound,double seconds,
                       int warmIndex=-1,bool directorEvaluated=false){
        const auto start=std::chrono::steady_clock::now();
        // Check the entire group before the first manual step changes its clock.
        const bool reuse=drive && directorEvaluated && (reset ? warmIndex>0 : dt>0);
        if(reuse) for(auto& l:leases){
            if(!l.directorReady) continue;
            const auto slot=l.directorSlot;
            if(slot>=bound.size() || bound[slot]!=l.actor || !DirectorUpdated(il,l,wind)){
                l.directorReady=false;
                if(!(l.directorRequestedDelta>0)) wind.RejectGroup(slot);
            }
        }
        for(auto& l:leases){
            const bool prepared=std::exchange(l.directorReady,false);
            if(reset && warmIndex<=0) {
                l.frames=l.moving=l.steps=l.warm=0;
                l.travel=l.peak=l.elapsed=l.stepDegrees=0; l.hipDrift=0.f;
                l.stepChanges=l.jobs=l.sources=0;
                l.directorSteps=l.manualSteps=0;
                l.directorEndClock=0;
                l.directorZeroDelta=0;
                l.directorTimedCalls=0;
                l.directorClockSeeks=0;
                l.directorRequestedDelta=0;
            }
            std::array<Quat,8> beforeStep{};
            bool stepped=false;
            if(drive && !l.failed && l.resumeMode>=0 && (reset || dt>0)){
                Graph g(il,il.gcTarget(l.player));
                if(g.identity!=l.graph || g.UpdateMode()!=StageActorRuntime::ManualMode(il)){
                    l.failed=true;continue;
                }
                // After a reset the first step must still seed the solver.
                // Reuse only when this sample supplies fresh evidence.
                if(reuse && prepared && (l.directorRequestedDelta>0 || wind.CanReuse(l.directorSlot))){
                    beforeStep=l.beforeDirector;
                    ++l.directorSteps;
                    if(reset) ++l.warm;
                    else {++l.steps;stepped=true;}
                }else{
                    auto* hips=l.hips?il.gcTarget(l.hips):nullptr;
                    auto pos=[&](){return hips?il.ReadValue<Vec>(position,hips):Vec{};};
                    Graph::SourcePause pause(g);
                    l.sources=unsigned(pause.savedCount);
                    l.jobs=pause.jobs;
                    if(!pause.ready){l.failed=true;continue;}
                    l.campus=pause.campusRoot;
                    const auto before=pos();
                    if(!reset) for(size_t i=0;i<std::min(l.hair.size(),beforeStep.size());++i)
                        beforeStep[i]=il.ReadValue<Quat>(l.readRotation,il.gcTarget(l.hair[i]));
                    const int n=reset && warmIndex<0 ? StageActorRuntime::settleSteps:1;
                    const auto slot=std::find(bound.begin(),bound.end(),l.actor);
                    const size_t index=slot==bound.end()?bound.size():size_t(slot-bound.begin());
                    for(int i=0;i<n;++i){
                        const float delta=reset?StageActorRuntime::fixedStep:dt;
                        const auto step=[&](){return g.Step(delta);};
                        if(!wind.Evaluate(il,index,step,&pause.campusRoot,seconds,n-i-1,delta)){l.failed=true;break;}
                        ++l.manualSteps;
                        if(reset) ++l.warm;
                        else {++l.steps;stepped=true;}
                    }
                    const auto after=pos();
                    float square=0;
                    for(int i=0;i<3;++i) square+=(before[i]-after[i])*(before[i]-after[i]);
                    l.hipDrift=std::max(l.hipDrift,std::sqrt(square));
                }
            }
            // acos is decreasing: only convert the two winning cosines per actor.
            double minCos=1,stepCos=1;
            auto cosine=[](const Quat& q,const Quat& prev){
                double d=0,a=0,b=0;
                for(int k=0;k<4;++k){
                    double x=q[k], y=prev[k];
                    d+=x*y;a+=x*x;b+=y*y;
                }
                return a*b>.1?std::min(1.,std::abs(d)/std::sqrt(a*b)):1.;
            };
            for(size_t i=0;i<l.hair.size();++i){
                auto q=il.ReadValue<Quat>(l.readRotation,il.gcTarget(l.hair[i]));
                minCos=std::min(minCos,cosine(q,l.previous[i]));
                if(stepped && i<beforeStep.size()) stepCos=std::min(stepCos,cosine(q,beforeStep[i]));
                l.previous[i]=q;
            }
            l.cachedHairHash.reset();
            if(!reset && dt>0){
                const double maxAngle=114.591559*std::acos(minCos);
                const double stepAngle=114.591559*std::acos(stepCos);
                l.stepDegrees+=stepAngle;l.stepChanges+=stepAngle>.01;
                ++l.frames; l.moving+=maxAngle>.01;
                l.elapsed+=dt; l.travel+=maxAngle;l.peak=std::max(l.peak,maxAngle);
            }
        }
        if(drive && !reset && dt>0) {
            physicsNs+=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
            ++physicsSamples;
        }
    }
    const char* Driver(int id,bool drive) const {
        for(const auto& l:leases) if(l.actor==id){
            if(!drive) return "game";
            if(l.failed || l.resumeMode<0) return "unavailable";
            return l.steps || l.warm ? "stage" : "pending";
        }
        return "unavailable";
    }
    std::string ClockReport()const{
        std::string s="[";
        for(auto& l:leases){
            if(s.size()>1)s+=",";
            auto n=[](auto v){return std::to_string(v);};
            s+=R"({"id":)"+n(l.actor)+R"(,"steps":)"+n(l.steps)+R"(,"warm":)"+n(l.warm)+
                R"(,"directorSteps":)"+n(l.directorSteps)+R"(,"manualSteps":)"+n(l.manualSteps)+
                R"(,"directorClockBefore":)"+n(l.directorClock)+R"(,"directorClockAfter":)"+n(l.directorEndClock)+
                R"(,"directorZeroDelta":)"+n(l.directorZeroDelta)+
                R"(,"directorTimedCalls":)"+n(l.directorTimedCalls)+R"(,"directorRequestedDelta":)"+n(l.directorRequestedDelta)+
                R"(,"directorClockSeeks":)"+n(l.directorClockSeeks)+
                R"(,"jobs":)"+n(l.jobs)+R"(,"sources":)"+n(l.sources)+R"(,"failed":)"+n(l.failed)+R"(,"maxHipDelta":)"+n(l.hipDrift)+
                R"(,"hairRepairs":0,"hair":)"+n(l.hair.size())+R"(,"hash":)"+n(l.HairHash())+
                R"(,"frames":)"+n(l.frames)+R"(,"moving":)"+n(l.moving)+R"(,"seconds":)"+n(l.elapsed)+
                R"(,"stepDegrees":)"+n(l.stepDegrees)+R"(,"stepChanges":)"+n(l.stepChanges)+R"(,"travel":)"+n(l.travel)+R"(,"peak":)"+n(l.peak)+"}";
        }
        return s+"]";
    }

    uint32_t restored{};
    uint32_t unavailable{};
    uint32_t controllerRestored{};
    uint32_t controllerUnavailable{};
    uint32_t posesRestored{};
    uint32_t posesUnavailable{};

    void Remember(UnityIl2CppBridge& il, int actor, void* player, void* root) {
        if (!actor || std::any_of(leases.begin(), leases.end(), [actor](const Lease& lease) { return lease.actor == actor; }))
            return;
        const Graph graph(il, player);
        const bool playing=graph.Playing();
        // A previous stage can leave the photographic player stopped but
        // valid in Manual mode. Evaluate it without starting its controller.
        if (playing || (graph.identity.handle && graph.UpdateMode()==StageActorRuntime::ManualMode(il) && graph.UpdateMode()>=0)) {
            if (auto* pin = il.gcNew(player, false)) {
                const actor_parameter_probe::Reflection reflect;
                auto* getBase = player && reflect.objectClass ? il.classGetMethod(
                    reflect.objectClass(player), "GetPlayingBaseController", 0) : nullptr;
                const Controller controller{il, il.Invoke(getBase, player)};
                auto* savedController = controller.Is("IsValid") && controller.Is("IsPlaying") && !controller.Is("IsPause")
                    ? il.gcNew(controller.object, false) : nullptr;
                Lease lease{actor, pin, savedController, graph.identity, graph.UpdateMode()};
                lease.wasPlaying=playing;
                graph.RememberTimes(lease.times);
                RememberPose(il, root, lease);
                leases.push_back(std::move(lease));
            }
        }
    }

    template<size_t Count, class Reset>
    void ReleaseUnselected(UnityIl2CppBridge& il, const std::array<int, Count>& selected, Reset reset) {
        std::erase_if(leases, [&](const Lease& lease) {
            if (std::find(selected.begin(), selected.end(), lease.actor) != selected.end()) return false;
            const Graph graph(il, il.gcTarget(lease.player));
            const bool sameGraph = graph.identity == lease.graph;
            if (sameGraph) graph.RestoreTimes(lease.times);
            if (lease.controller) {
                const Controller controller{il, il.gcTarget(lease.controller)};
                if (sameGraph && controller.Restore()) ++controllerRestored;
                else ++controllerUnavailable;
                il.gcFree(lease.controller);
            }
            const bool posed = sameGraph && RestorePose(il, lease);
            if (posed) ++posesRestored;
            else ++posesUnavailable;
            const bool resetDone = posed && reset(lease.actor);
            if(sameGraph && !lease.wasPlaying){
                if(graph.Playing()) il.InvokeSetter(il.classGetMethod(graph.klass,"Stop",0),graph.Raw(),nullptr);
                if(graph.UpdateMode()!=lease.updateMode){
                    int mode=lease.updateMode;
                    void* args[]{&mode};
                    il.InvokeSetter(il.classGetMethod(graph.klass,"SetTimeUpdateMode",1),graph.Raw(),args);
                }
                if(!graph.Playing() && graph.UpdateMode()==lease.updateMode) ++restored;
                else ++unavailable;
            } else if (sameGraph && graph.Resume(lease.updateMode)) {
                ++restored;
                if (resetDone) graph.Step();
            } else ++unavailable;
            for(auto* h:lease.hair) il.gcFree(h);
            for (const auto& bone : lease.pose) il.gcFree(bone.transform);
            if (lease.hips) il.gcFree(lease.hips);
            if (lease.root) il.gcFree(lease.root);
            il.gcFree(lease.player);
            return true;
        });
    }

    template<size_t Count>
    void ReleaseUnselected(UnityIl2CppBridge& il, const std::array<int, Count>& selected) {
        ReleaseUnselected(il, selected, [](int) { return false; });
    }

    void ReleaseAll(UnityIl2CppBridge& il) {
        ReleaseUnselected(il, std::array<int, 0>{});
    }
};
}

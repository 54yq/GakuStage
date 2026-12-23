#pragma once
#include <cmath>

namespace GakuStage {

// The Unity frame delta may be capped on a long frame while the mixer keeps
// playing. Correct only the visual target. Ignore sample block jitter, stale
// positions after a loop and invalid readings. Never move a running clock back.
inline double CatchUpLiveVisual(double predicted,double audio,double duration) {
    return std::isfinite(audio) && audio<=duration && audio-predicted>.040 ? audio : predicted;
}

// A controlled director can hold its last sample while its parent keeps
// playing. Only accept the held endpoint, not an arbitrary stalled child.
inline bool LiveAtHeldEnd(double target, double child, double duration) {
    return std::isfinite(duration) && duration > 0. && target >= duration &&
           std::abs(child - duration) <= .001;
}

inline bool LiveChildDrifted(double target, double child, double duration) {
    if (!std::isfinite(child) || child < 0.) return false;
    if (std::abs(child - target) <= .25) return false;
    return !LiveAtHeldEnd(target, child, duration);
}

// Tick can precede Unity animation. Accept either edge of the current
// frame and require two consecutive outliers on the same side.
struct LiveMasterDrift {
    int direction{};
    bool Observe(double previous, double target, double master, bool continuous) {
        int side = 0;
        if (continuous && previous >= 0 && target > previous && std::isfinite(master))
            side = master > target + .040 ? 1 : master < previous - .040 ? -1 : 0;
        const bool correct = side && direction == side;
        direction = correct ? 0 : side;
        return correct;
    }
};

// Observe the previous Stage output at the next main tick. The loader may
// already own EndCameraRendering. Never count elapsed ticks as draws.
// Two passes let UI/material changes made during the first draw reach the second.
struct LivePrerender {
    enum class Phase { Off, Loading, Warm, Film, Rewind, Ready, Failed };
    Phase phase{};
    unsigned long long since{}, lastFrame{}, lastWrites{};
    unsigned draws{}, film{};
    bool Pending() const {
        return phase==Phase::Loading || phase==Phase::Warm || phase==Phase::Film || phase==Phase::Rewind;
    }
    bool Blocks() const { return Pending() || phase==Phase::Failed; }
    void Begin(unsigned long long now) { *this={}; phase=Phase::Loading; since=now; }
    void ObserveOutput(unsigned long long frame,unsigned long long writes,bool submitted) {
        const bool fresh=frame>lastFrame && writes>lastWrites;
        lastWrites=writes;
        if (phase==Phase::Loading || frame<lastFrame) {
            lastFrame=frame;
            draws=0;
        } else if (frame!=lastFrame) EndFrame(frame,fresh && submitted);
    }
    void EndFrame(unsigned long long frame,bool submitted=true) {
        if ((phase==Phase::Warm || phase==Phase::Film || phase==Phase::Rewind) && frame && frame!=lastFrame) {
            lastFrame=frame;
            draws=submitted?draws+1:0;
        }
    }
    void Step(unsigned long long now,bool resources,bool camera,bool aligned,bool error,unsigned films=0) {
        if (!Pending()) return;
        if (error || now-since >= (phase==Phase::Loading?60000u:10000u)) {
            phase=Phase::Failed;
            return;
        }
        if (!resources || !camera) { draws=0; return; }
        if (phase==Phase::Loading) phase=Phase::Warm;
        else if (draws<2) return;
        else if (phase==Phase::Warm) phase=films?Phase::Film:Phase::Rewind;
        else if (phase==Phase::Film) { if (++film>=films) phase=Phase::Rewind; }
        else if (aligned) phase=Phase::Ready;
        else { draws=0; return; }
        draws=0;
        since=now;
    }
};

// The request remains visible to the UI while the actual graphs, audio and
// capture stay parked at the Stage in-point for a completed Unity frame.
struct StageStartGate {
    enum class Action { Normal, Wait, Prepare, Release, Failed };
    bool pending{}, prepared{};
    double target{};
    unsigned long long render{}, since{};
    void Arm() { *this={}; pending=true; }
    static bool Matches(double a,double b) {
        return std::isfinite(a) && a>=0 && std::abs(a-b)<=.00051;
    }
    Action Step(bool playing,bool ready,double time,unsigned long long frame,
                bool requireRender,bool aligned,unsigned long long now) {
        if (!playing) *this={};
        if (!pending) return Action::Normal;
        if (!ready) { prepared=false; return Action::Wait; }
        if (!prepared || target!=time) {
            target=time; render=frame; since=now; prepared=true;
            return Action::Prepare;
        }
        if (aligned && (!requireRender || frame!=render)) {
            *this={}; return Action::Release;
        }
        if (now-since<2000) return Action::Wait;
        *this={}; return Action::Failed;
    }
};

// The prepared Actor asset is a child director detached from MasterTimeline.
// Run its own graph on the same Unity clock as the presentation master.
struct EngineLiveTransport {
    void *mode{}, *rebuild{}, *initial{}, *position{}, *play{}, *resume{}, *pause{}, *evaluate{}, *time{}, *state{};
    bool started{}, running{};
    // Only during the Stage tick. Unity captureDeltaTime drives GameTime,
    // while UnscaledGameTime follows the wall clock on this player.
    inline static thread_local int playbackClock=2;
    inline static thread_local bool releasing=false;
    // Switching from manual evaluation to realtime must also wake the CRI
    // mixer. A matching timestamp alone only proves the paused pose is ready.
    inline static thread_local bool reuseMasterPose=false;
    struct ReleaseScope {
        bool previous=releasing, previousMaster=reuseMasterPose;
        explicit ReleaseScope(bool release, bool hasMovie=false) {
            releasing=release;
            reuseMasterPose=release && (!hasMovie || playbackClock==1);
        }
        ~ReleaseScope() { releasing=previous; reuseMasterPose=previousMaster; }
    };
    struct ClockScope {
        int previous=playbackClock;
        explicit ClockScope(bool offline){playbackClock=offline?1:2;}
        ~ClockScope(){playbackClock=previous;}
    };
    int currentClock=2;
    double lastRequest{-1.}, observed{-1.};
    // Only bound for independent stage tracks with DirectorWrapMode.Hold.
    double holdEnd{};
    unsigned corrections{};

    // Unity PlayableHandle and PlayableGraph are versioned value types.
    struct Handle { void* ptr{}; unsigned version{}; };
    void *graph{}, *roots{}, *root{}, *valid{}, *getSpeed{}, *setSpeed{};
    Handle adjusted{};
    double baseSpeed{1.}, applied{1.};
    int streak{};
    unsigned trims{};

    template<class IL>
    void ResolveRate(IL& il, void* directorClass) {
        auto* g=il.FindClass("UnityEngine.Playables","PlayableGraph");
        auto* h=il.FindClass("UnityEngine.Playables","PlayableHandle");
        if (!directorClass || !g || !h) return;
        graph=il.classGetMethod(directorClass,"get_playableGraph",0);
        roots=il.classGetMethod(g,"GetRootPlayableCount",0);
        root=il.classGetMethod(g,"GetRootPlayableInternal",1);
        valid=il.classGetMethod(h,"IsValid",0);
        getSpeed=il.classGetMethod(h,"GetSpeed",0);
        setSpeed=il.classGetMethod(h,"SetSpeed",1);
    }
    template<class IL>
    void RestoreRate(IL& il) {
        streak=0;
        if constexpr (requires { il.ReadBool(valid,&adjusted); }) {
            if (adjusted.ptr && il.ReadBool(valid,&adjusted) &&
                il.template ReadValue<double>(getSpeed,&adjusted,NAN)==applied) {
                void* args[]{&baseSpeed};
                if (!il.InvokeSetter(setSpeed,&adjusted,args)) return;
            }
        }
        adjusted={};
        applied=baseSpeed=1.;
    }
    template<class IL>
    void Follow(IL& il,void* director,double error) {
        if constexpr (requires { il.ReadBool(valid,&adjusted); il.template ReadValue<Handle>(root,director,{},nullptr); }) {
            if (!graph || !roots || !root || !valid || !getSpeed || !setSpeed) return;
            // Ignore frame jitter. Require sustained error before applying a
            // bounded rate change. Never step physics or seek to trim a frame.
            if (std::abs(error)<(adjusted.ptr?.010:.030)) { RestoreRate(il); return; }
            const int sign=error>0?1:-1;
            if (sign*streak<0) RestoreRate(il);
            if (sign*streak<4) { streak+=sign; if (sign*streak<4) return; }
            if (!adjusted.ptr) {
                auto g=il.template ReadValue<Handle>(graph,director,{});
                if (!g.ptr || il.template ReadValue<int>(roots,&g,0)!=1) return;
                int index=0;
                void* args[]{&index};
                auto h=il.template ReadValue<Handle>(root,&g,{},args);
                if (!h.ptr || !il.ReadBool(valid,&h)) return;
                const double speed=il.template ReadValue<double>(getSpeed,&h,NAN);
                if (!std::isfinite(speed) || speed<=0.) return;
                adjusted=h;
                baseSpeed=applied=speed;
            } else if (!il.ReadBool(valid,&adjusted) ||
                       il.template ReadValue<double>(getSpeed,&adjusted,NAN)!=applied) {
                adjusted={}; streak=0; return;
            }
            double target=baseSpeed*(1.-sign*(std::abs(error)>.040?.04:.015));
            if (target==applied) return;
            void* args[]{&target};
            if (il.InvokeSetter(setSpeed,&adjusted,args)) { applied=target; ++trims; }
            else RestoreRate(il);
        }
    }

    template<class IL>
    bool Resolve(IL& il, void* directorClass) {
        if (!directorClass) return false;
        auto method = [&](const char* name, int n) { return il.classGetMethod(directorClass, name, n); };
        mode = method("set_timeUpdateMode", 1);
        rebuild = method("RebuildGraph", 0);
        initial = method("set_initialTime", 1);
        position = method("set_time", 1);
        time = method("get_time", 0);
        state = method("get_state", 0);
        play = method("Play", 0);
        resume = method("Resume", 0);
        pause = method("Pause", 0);
        evaluate = method("Evaluate", 0);
        return Ready();
    }
    bool Ready() const {
        return mode && rebuild && initial && position && time && state && play && resume && pause && evaluate;
    }
    void Stopped() {
        started = running = false;
        lastRequest = observed = -1.;
    }
    template<class IL>
    bool Control(IL& il, void* director, double seconds, bool paused, bool seek, bool holdOnPause = false) {
        if (!Ready() || !director || !std::isfinite(seconds) || seconds < 0) return false;
        void* stamp[]{&seconds};
        auto command = [&](void* method, void** args = nullptr) { return il.InvokeSetter(method, director, args); };
        // A director with Hold/None may already have stopped at its end
        // when a repeat, seek or cast change arrives.
        if (started && running && il.template ReadValue<int>(state, director, -1) == 0 &&
            (seek || seconds < lastRequest)) { RestoreRate(il); Stopped(); }
        const bool first = !started;
        if(first || currentClock!=playbackClock){
            int desired=playbackClock;
            void* update[]{&desired};
            if(!command(mode,update))return false;
            currentClock=desired;
        }
        if (first) {
            // Prepared graphs were built in Manual mode. Rebuild only on
            // acquisition, after setting the clock and restoring bindings.
            if (!command(initial, stamp) ||
                !command(rebuild) || !command(play)) return false;
            started = running = true;
        }
        // Only the character director can hold its current evaluated pose.
        // First acquisition and explicit scrubs still need a sampled frame.
        const bool freeze = holdOnPause && paused && running && !first && !seek;
        const bool change = paused == running;
        if (paused || seek || change || first) RestoreRate(il);
        if (paused && running) {
            if (!command(pause)) return false;
            running = false;
        }
        observed = il.template ReadValue<double>(time, director, NAN);
        if (!std::isfinite(observed)) { RestoreRate(il); return false; }
        const bool held = running && !first && !seek && seconds >= lastRequest &&
            LiveAtHeldEnd(seconds, observed, holdEnd);
        const bool drift = running && !first && !held && std::abs(observed - seconds) > .25;
        const bool preparedResume = releasing && change && !paused && !first && !seek &&
            StageStartGate::Matches(observed,seconds) && StageStartGate::Matches(lastRequest,seconds);
        const bool reposition = !freeze && !preparedResume &&
            (seek || change || drift || (paused && seconds != lastRequest));
        if (drift || held) RestoreRate(il);
        else if (!paused && !seek && !first && !change && seconds>lastRequest)
            Follow(il,director,observed-seconds);
        // No zero-delta Evaluate on running frames. The engine samples the
        // new time on its next animation update. A paused scrub needs one pose.
        if (reposition && (!command(position, stamp) || (paused && !command(evaluate)))) return false;
        if (drift) ++corrections;
        if (!paused && !running) {
            if (!command(resume)) return false;
            running = true;
        }
        lastRequest = seconds;
        return true;
    }
};

} // namespace GakuStage


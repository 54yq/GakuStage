#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <cstdio>

namespace GakuStage {
struct EngineProportionTest {
    using Vec = NativePerformance::Vec;
    inline static Vec scales[2]{{1,1,1},{1,1,1}};
    inline static Vec pivot[2]{}, travel{2,1,-3}, mark{6,4,7}, point{};
    inline static int pelvis[2]{};
    // Parent turned 90 degrees, scaled by two. World travel is independent of the mark.
    static Vec Position(int i,bool hips) {
        Vec result{mark[0]+2*pivot[i][2],mark[1]+2*pivot[i][1],mark[2]-2*pivot[i][0]};
        if (hips) for (int j=0;j<3;++j) result[j]+=travel[j]*scales[i][j];
        return result;
    }
    inline static int writes{}, pins{}, root, motionNode;
    inline static void* lastTarget{};
    inline static void* targets[3]{};
    inline static int layoutCalls{}, clockReads{}, frame{41}, aoWrites{}, controllers[3], ao[3];
    inline static double now=1.;
    inline static bool alive = true, reject{};
    static void* Invoke(void* m, void* obj, void** args, void** ex) {
        std::string_view name(static_cast<char*>(m));
        if (name=="frame") return &frame;
        if (name=="ao") {++aoWrites;return nullptr;}
        if (name=="alive") return &alive;
        if (name=="time") {++clockReads;return &now;}
        if (name=="layout") {
            lastTarget=args[0];++layoutCalls;
            for(int k=0;k<3;++k) if(obj==controllers+k) targets[k]=args[0];
            return nullptr;
        }
        const bool hip=obj==pelvis || obj==pelvis+1;
        const int i=obj==pelvis+1 || obj==scales+1;
        if (name=="parent") return hip ? static_cast<void*>(&scales[i]) : &root;
        if (name=="world") return &scales[i];
        if (name=="local") return obj;
        if (name=="pivot") return &pivot[i];
        if (name=="move") {std::memcpy(pivot[i].data(),args[0],sizeof(Vec));return nullptr;}
        if (name=="position" && obj==&root) return &mark;
        if (name=="position" && obj==&motionNode) {
            point={mark[0]+travel[0],mark[1],mark[2]+travel[2]};
            return &point;
        }
        if (name=="position") {point=Position(i,hip);return &point;}
        if (name=="inverse") {
            auto* v=static_cast<float*>(args[0]);
            point={-v[2]/2,v[1]/2,v[0]/2};return &point;
        }
        assert(name=="set");
        ++writes;
        if (reject) *ex=&root;
        else *static_cast<Vec*>(obj)=*static_cast<Vec*>(args[0]);
        return nullptr;
    }
    static void ExternalModel(NativePerformance& p,UnityIl2CppBridge& il,
                              const NativePerformance::PausedActorSample& sample) {
        auto& a=p.actors[0];
        a.controllerId=-1234; // different from the Stage animation id
        p.actors[1].controller=controllers+1;
        p.actors[1].controllerId=42; // native
        struct Reader { float base; bool scanning{}; } reader{1.042677f};
        auto& base=reader.base;
        assert(p.ModelScaleStatus(0)=="null");
        p.SetExternalScaleReader(&reader,[](void* ctx,int controller){
            auto& state=*static_cast<Reader*>(ctx);
            assert(state.scanning); // never from Web control/status or the render path
            return controller==-1234?state.base:0.f;
        });
        auto scan=[&](){
            reader.scanning=true;
            for(auto& actor:p.actors) actor.modelScaleBase=p.ScanExternalBaseScale(actor.controllerId);
            reader.scanning=false;
        };
        assert(p.ModelScaleStatus(0)=="null" && !p.SetModelScale(0,a.id,100));
        scan();
        auto check=[&](float expected,bool manual){
            GakuMotion::jsonlite::Value state;
            std::string error;
            assert(GakuMotion::jsonlite::ParseText(p.ModelScaleStatus(0),state,error));
            assert(state.IntPath("actor",0)==a.id && state.BoolPath("manual",!manual)==manual);
            assert(std::abs(state.FloatPath("percent",0)-expected)<.0001f);
            assert(state.FloatPath("min",0)==std::max(25.f,base*25.f));
            assert(state.FloatPath("max",0)==std::min(400.f,base*400.f));
            assert(state.FloatPath("min",0)<=100.f && state.FloatPath("max",0)>=100.f);
            for(float scale:scales[0]) assert(std::abs(scale*base*100.f-expected)<.0001f);
            for(int k:{0,2}) assert(std::abs(Position(0,true)[k]-mark[k]-travel[k])<.00001f);
        };
        const auto untouched=scales[1];
        auto pause=[&](){
            assert(p.ControlEngineCast(il,sample,true,false));
            assert(scales[1]==untouched);
        };
        p.actorProportion={0,.980374f};
        assert(p.SetModelScale(0,a.id,0));
        pause();
        assert(p.actorProportionEnabled[0] && !p.UseNativeCameraHeight());
        check(102.2214f,false);
        assert(p.ModelScaleStatus(-1)=="null" && p.ModelScaleStatus(1)=="null");
        assert(!p.SetModelScale(1,2,100) && !p.SetModelScale(0,2,100));
        assert(!p.SetModelScale(-1,a.id,100) && !p.SetModelScale(3,a.id,100));
        for(float bad:{-1.f,25.f,401.f,NAN,INFINITY}) assert(!p.SetModelScale(0,a.id,bad));
        assert(p.SetModelScale(0,a.id,100));
        pause(); check(100,true);
        const int before=writes;
        for(int i=0;i<60;++i) pause();
        assert(writes==before);
        assert(p.SetModelScale(0,a.id,97.25f));
        pause(); check(97.25f,true);
        p.SetActorProportionEnabled(false,0);
        pause(); check(100.f*base,false);
        assert(!p.UseNativeCameraHeight() && !p.engineScales[0].proportionBone);
        assert(p.SetModelScale(0,a.id,115));
        pause(); check(115,true);
        assert(!p.actorProportionEnabled[0]);
        p.SetActorProportionEnabled(true,0);
        pause(); check(102.2214f,false);
        // No source proportion. A manual adjustment never re-routes the camera.
        p.actorProportion={};
        base=.75f;
        scan();
        pause(); check(75,false);
        assert(p.UseNativeCameraHeight() && p.ActorProportionStatus(0)=="null");
        assert(!p.SetModelScale(0,a.id,301));
        assert(p.SetModelScale(0,a.id,100));
        pause(); check(100,true);
        assert(p.UseNativeCameraHeight() && p.ActorProportionStatus(0)=="null");
        // A recycled animation id must not carry over the previous controller's override.
        a.controllerId=55;
        scan();
        pause();
        assert(p.ModelScaleStatus(0)=="null" && !p.engineScales[0].proportionBone);
        a.controllerId=-1234;
        scan();
        pause(); check(75,false);
        assert(p.SetModelScale(0,a.id,110));
        pause(); check(110,true);
        p.ReleaseEngineCast(il);
        check(75,false);
        p.SetExternalScaleReader(nullptr,nullptr);
        p.SetActorProportionEnabled(false);
        assert(p.ModelScaleStatus(0)=="null");
        puts("External scale: paused edits, 100% source size, slot isolation, camera routing, release OK");
    }
    static void Run(int argc,char** argv) {
        static NativePerformance p;
        UnityIl2CppBridge il;
        il.gcTarget=il.objectUnbox=[](void* v){return v;};
        il.gcNew=[](void* v,bool){++pins;return v;};
        il.gcFree=[](void*){--pins;};
        il.runtimeInvoke=Invoke;
        p.objectAlive=(void*)"alive";
        p.proportionGetParent=(void*)"parent";
        p.getBoneLocalScale=(void*)"local";
        p.getBoneWorldScale=(void*)"world";
        p.setBoneLocalScale=(void*)"set";
        p.getPosition=(void*)"position";
        p.readScalePivot=(void*)"pivot";
        p.writeScalePivot=(void*)"move";
        p.inverseLayoutVector=(void*)"inverse";
        p.engineLive=true;
        assert(p.UseNativeCameraHeight());
        p.SetNativeCameraHeightEnabled(false);
        assert(!p.UseNativeCameraHeight());
        p.SetNativeCameraHeightEnabled(true);
        assert(p.UseNativeCameraHeight());
        p.actorProportion={0,.9f};
        assert(!p.UseNativeCameraHeight());
        p.unitProportionScales[1]=.8f;
        p.proportionReferenceCharacter="test";
        for (int i=0;i<2;++i) {
            NativePerformance::Actor a{};
            a.id=p.bound[i]=i+1;
            a.root=&root;
            a.seatPelvis=&pelvis[i];
            a.humanScale=1.f;
            p.actors.push_back(a);
        }
        auto tick=[&](){p.UpdateEngineProportions(il,1.);};
        p.SetActorProportionEnabled(false);
        tick();
        assert(!writes && !p.UseNativeCameraHeight());
        p.SetActorProportionEnabled(true,0);
        for(int i=0;i<600;++i) tick();
        assert(writes==1 && scales[0][0]==.9f && scales[1][0]==1 && !p.UseNativeCameraHeight());
        p.SetNativeCameraHeightEnabled(false);
        assert(!p.UseNativeCameraHeight());
        p.SetNativeCameraHeightEnabled(true);
        assert(p.SameScale(Position(0,true),{8,4.9f,4}));
        mark={-4,5,11};
        travel={-3,2,8};
        tick();
        assert(p.SameScale(Position(0,true),{-7,6.8f,19}));
        p.SetActorProportionEnabled(true,1);
        tick();
        assert(scales[1][0]==.8f && pins==2);
        p.bindingValid=p.engineTransport.running=true;
        p.faceProbeFrame=(void*)"frame";
        for(int i=0;i<2;++i) p.actors[i].controller=controllers+i;
        auto& rt=p.actorRuntime;
        rt.initialized=true; rt.alive=(void*)"alive"; rt.aoType=&root; rt.aoUpdate=(void*)"ao";
        rt.aoReflect.objectClass=[](void*)->void*{return &root;};
        rt.aoReflect.getField=[](void*,const char*)->void*{return &root;};
        rt.aoReflect.fieldType=[](void*)->void*{return &root;};
        rt.aoReflect.typeCode=[](void*){return 0x12;};
        rt.aoReflect.readField=[](void* obj,void*,void* out){
            *static_cast<void**>(out)=ao+(static_cast<int*>(obj)-controllers);
        };
        pivot[0]=pivot[1]={};
        p.PoseBoundary(il,ao+2);
        assert(p.nativeAOCalls==0 && pivot[0]==Vec{} && pivot[1]==Vec{});
        p.PoseBoundary(il,ao);
        assert(p.nativeAOCalls==1 && pivot[1]==Vec{} && !aoWrites);
        p.PoseBoundary(il,nullptr);
        for(int i=0;i<2;++i) for(int j:{0,2})
            assert(std::abs(Position(i,true)[j]-mark[j]-travel[j])<.00001f);
        assert(aoWrites==1 && p.earlyPoseRepairs==2);
        p.PoseBoundary(il,nullptr);
        assert(aoWrites==1);
        pivot[0]={};
        p.PoseBoundary(il,nullptr);
        assert(aoWrites==2);
        ++frame;
        p.PoseBoundary(il,ao);p.PoseBoundary(il,ao+1);p.PoseBoundary(il,nullptr);
        assert(aoWrites==2 && p.nativeAOCalls==3);
        p.DisconnectPoseUpdates();
        p.faceProbeFrame=nullptr;
        for(auto& a:p.actors) a.controller=nullptr;
        p.bindingValid=p.engineTransport.running=false;
        puts("Two slots: before native AO, missing AO, late displacement, duplicate canvas and unrelated actor OK");
        scales[0]={1.1f,1.1f,1.1f};
        tick();
        p.SetActorProportionEnabled(false,0);
        tick();
        assert(scales[0][0]==1.1f && !p.UseNativeCameraHeight());
        assert(pivot[0]==Vec{});
        scales[1]={.7f,.7f,.7f};
        p.ReleaseEngineCast(il);
        assert(scales[1][0]==.7f && !pins);
        p.SetActorProportionEnabled(false);
        p.SetActorProportionEnabled(true,0);
        reject=true;
        tick();
        assert(!pins && !p.UseNativeCameraHeight());
        reject=false;
        tick();
        p.ReleaseEngineCast(il);
        assert(!pins && scales[0][0]==1.1f);
        scales[0]={1,1,1};
        p.actorProportion.referenceScale=1.25f;
        for(int frame=0;frame<600;++frame) {
            mark[0]=frame*.01f;
            travel[2]=std::sin(frame*.05f);
            tick();
            assert(p.SameScale(Position(0,true),{mark[0]-3,7.5f,11+travel[2]}));
        }
        pivot[0]={1,2,3};
        p.ReleaseEngineCast(il);
        assert((pivot[0]==Vec{1,2,3}) && !pins);
        p.SetActorProportionEnabled(false);
        // hkne001, hume, paused at 34.978405. A native Y-only edit must
        // never become a second copy of the large XZ correction.
        pivot[0]={};
        mark={0,2,0};
        travel={-.452236f,1.64554f,-7.273098f};
        p.actorProportion.referenceScale=1.055125f;
        p.SetActorProportionEnabled(true,0);
        tick();
        pivot[0][1]=.00002f;
        tick();
        const auto error=Position(0,true)[2]-travel[2];
        std::printf("Y-only native edit: Z error %.6f m\n",error);
        if (std::abs(error)>.00001f) std::exit(2);
        p.SetActorProportionEnabled(false);
        tick();
        assert(p.SameScale(pivot[0],{0,.00002f,0}));
        p.bindingValid=true;
        p.observingWrites=p.currentCameraValid=true;
        p.SetActorProportionEnabled(true,0);
        pivot[0]={};
        tick();
        const auto corrected=pivot[0];
        p.engineTransport.running=true;
        std::string lines;
        p.actorReturnLog.context=&lines;
        p.actorReturnLog.write=[](void* ctx,GakuLogLevel,const char* line){ *static_cast<std::string*>(ctx)+=line; };
        p.BeginPlacementLog("test-stage");
        p.traceRender=true;
        const auto savedTravel=travel;
        travel[2]+=1.f;
        p.FinishEngineProportions(il);
        const float lateError=Position(0,true)[2]-travel[2];
        printf("Hips-only late Z error %.6f m\n",lateError);
        if (std::abs(lateError)>.00001f) std::exit(3);
        assert(lines.find("stage=test-stage phase=bind")!=std::string::npos);
        assert(lines.find("status=relative-motion")!=std::string::npos);
        assert(lines.find("actualLocalXZ=")!=std::string::npos);
        assert(lines.find("status=readback")!=std::string::npos);
        puts("Placement bind, late motion and render readback log OK");
        travel=savedTravel;
        p.FinishEngineProportions(il);
        p.engineTransport.running=false;
        for(int frame=0;frame<600;++frame) {
            // Simulate a native write after the ordinary tick, before output.
            pivot[0]={};
            if (frame%2) scales[0]={1,1,1};
            p.FinishEngineProportions(il);
            assert(p.SameScale(pivot[0],corrected));
            assert(std::abs(Position(0,true)[2]-travel[2])<.00001f);
            const int after=writes;
            p.FinishEngineProportions(il);
            assert(writes==after);
            pivot[0]={};
            tick();
            assert(p.SameScale(pivot[0],corrected)); // never leave the mesh displaced until render
        }
        assert(p.engineScales[0].lateOverrides==600);
        p.observingWrites=p.currentCameraValid=false;
        tick();
        assert(p.SameScale(pivot[0],corrected));
        pivot[0][0]+=.00003f;
        tick();
        assert(std::abs(pivot[0][0]-corrected[0]-.00003f)<.00001f);
        pivot[0][2]=.65f;
        p.SetActorProportionEnabled(false);
        tick();
        assert(p.SameScale(pivot[0],{.00003f,0,.65f}) && !pins);
        puts("Late native overrides, per-axis release, repeated render, camera handoff OK");
        p.suitcaseStage=true;
        p.actors[0].movementRoot=&motionNode;
        p.actors[0].head=&pelvis[0];
        p.actorProportion.referenceScale=1.130107f;
        p.SetActorProportionEnabled(true,0);
        p.engineTransport.running=true;
        p.observingWrites=p.currentCameraValid=true;
        travel={8.136151f,1.532985f,-4.198647f};
        pivot[0]={}; mark={0,2,0};
        tick();
        assert(!p.RepairDisplacedAnchor(il));
        // A camera-only repair leaves the already sampled mesh at -8.39 m.
        travel={.244173f,1.532985f,-7.425601f};
        pivot[0]={};
        assert(std::abs(Position(0,true)[2]-travel[2])>.96f);
        assert(p.RepairDisplacedAnchor(il,true));
        const Vec sampled=Position(0,true);
        assert(!p.RepairDisplacedAnchor(il,true));
        p.FinishEngineProportions(il);
        for(int j:{0,2}) assert(std::abs(sampled[j]-travel[j])<.00001f &&
            std::abs(Position(0,true)[j]-sampled[j])<.00001f);
        travel={8.136151f,1.532985f,-4.198647f};
        pivot[0]={};
        assert(p.RepairDisplacedAnchor(il));
        assert(!p.RepairDisplacedAnchor(il));
        travel[2]+=1.f;
        assert(p.RepairDisplacedAnchor(il));
        travel[2]-=1.f;
        p.engineTransport.running=false;
        assert(!p.RepairDisplacedAnchor(il));
        p.engineTransport.running=true;
        assert(p.RepairDisplacedAnchor(il));
        for(int frame=0;frame<300;++frame) {
            p.engineTransport.running=frame%3!=1;
            pivot[0]={.21f,0,.38f};
            tick();
            for(int j:{0,2}) assert(std::abs(Position(0,true)[j]-travel[j])<.00001f);
            pivot[0]={}; scales[0]={1,1,1};
            p.FinishEngineProportions(il);
            for(int j:{0,2}) assert(std::abs(Position(0,true)[j]-travel[j])<.00001f);
        }
        assert(!p.UseNativeCameraHeight());
        p.actors[0].head=nullptr;
        puts("Proportion Live: automatic camera compensation excluded");
        puts("hkne001 Move anchor: 8.136151 / -4.198647; 300 early and final position checks OK");
        p.engineTransport.running=p.suitcaseStage=p.observingWrites=p.currentCameraValid=false;
        p.actors[0].movementRoot=nullptr;
        p.SetActorProportionEnabled(false);tick();
        p.actorDirector=&root;
        p.engineLayoutSlots[0]=true;
        p.engineLayoutSetter=(void*)"layout";
        p.actors[0].controller=&root;
        p.getRotation=p.setPose=p.eulerMethod=(void*)"unused";
        assert(p.HasLayout(0) && !p.HasLayout(1));
        auto& t=p.engineTransport;
        t.mode=t.rebuild=t.initial=t.position=t.play=t.resume=t.pause=t.evaluate=t.state=(void*)"unexpected";
        t.time=(void*)"time";
        t.started=true;
        t.lastRequest=1.;
        NativePerformance::PausedActorSample sample{};
        sample.seconds=1.;
        const auto before=writes;
        for (int i=0;i<60;++i) assert(p.ControlEngineCast(il,sample,true,false));
        assert(clockReads==60 && !layoutCalls && writes==before);
        // Returning from a manual override reattaches the original native slot once.
        struct Slots { void* header[4]; void* slot; } slots{{},&root};
        p.engineLayout=&slots;
        il.arrayLength=[](void*)->uintptr_t{return 1;};
        p.engineControllers[0]=il.gcNew(&root,false);
        p.enginePlacement->settings[0].offset[0]=1.f;
        assert(p.ControlEngineCast(il,sample,true,false));
        assert(p.ControlEngineCast(il,sample,true,false));
        assert(layoutCalls==1 && clockReads==62);
        ExternalModel(p,il,sample);
        assert(!pins);
        struct CastMarks { void* header[4]; void* data[3]; } marks{{},{ao,ao+1,ao+2}};
        p.engineLayout=&marks;
        il.arrayLength=[](void*)->uintptr_t{return 3;};
        p.actors.resize(3);
        for (int k=0;k<3;++k) {
            p.actors[k].controller=controllers+k;
            p.actors[k].id=k+1;
        }
        for(int i=1;i<argc;++i){
            GakuMotion::jsonlite::Value profile;
            std::string error;
            assert(GakuMotion::jsonlite::ParseFile(argv[i],profile,error));
            p.layout.Load(profile.Find("actorLayout"));
            int count=0;
            auto* layout=profile.Find("actorLayout");
            assert(!layout || layout->Size()<=3);
            for(int k=0;k<3;++k) {
                bool expected=layout && k<layout->Size();
                assert(p.layout.Has(k)==expected);
                p.bound[k]=expected?k+1:0;
                count+=expected;
            }
            const int calls=layoutCalls;
            t.started=true;
            t.lastRequest=sample.seconds;
            assert(p.ControlEngineCast(il,sample,true,false));
            assert(p.ControlEngineCast(il,sample,true,false));
            assert(layoutCalls==calls+count);
            for(int k=0;k<3;++k) assert(targets[k]==(p.bound[k]?marks.data[k]:nullptr));
            p.ReleaseEngineCast(il);
            assert(!pins && !lastTarget);
            for(auto* target:targets) assert(!target);
        }
        printf("All native marks and release passed for %d profiles\n",argc-1);
        puts("Placement: untouched native slot, paused clock, reset to authored target OK");
        puts("XZ: magnification, reduction, moving mark, rotated parent, scrub, release OK");
        puts("Engine proportion: slots, replay, external edits, disable, failure, release OK");
    }
};
}
int main(int argc,char** argv){GakuStage::EngineProportionTest::Run(argc,argv);}

#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <cstdio>

namespace GakuStage {
struct CameraFineTest {
    static void ActorReadback() {
        UnityIl2CppBridge il;
        StageLightingProbe probe;
        probe.bridge=&il;
        assert(probe.ActorResult(nullptr)==R"({"additionalKeyword":null,"cookieKeyword":null,"controllersAfterExecute":null})");
        static int count=2, indices[]{0,15}, id=-23;
        static uint32_t data[]{42,0,0xffffffffu};
        static int8_t enabled=1, disabled=0;
        probe.boxedField=[](void* field,void*){return field;};
        probe.keywordField=&enabled;
        probe.cookieField=&disabled;
        probe.keywordEnabled=const_cast<char*>("keyword");
        probe.controllersField=&count;
        probe.constantField=data;
        probe.actorParts[0].offset=4;
        probe.actorParts[0].bytes=8;
        il.objectUnbox=il.objectGetClass=[](void* p){return p;};
        il.classGetMethod=[](void*,const char* method,int)->void*{return const_cast<char*>(method);};
        il.runtimeInvoke=[](void* method,void* obj,void** args,void**)->void*{
            std::string_view key(static_cast<char*>(method));
            if(key=="keyword")return args[0];
            if(key=="get_Count"||key=="get_index")return obj;
            if(key=="get_Item")return &indices[*static_cast<int*>(args[0])];
            if(key=="GetInstanceID")return &id;
            return nullptr;
        };
        assert(probe.ActorResult(nullptr)==R"({"additionalKeyword":true,"cookieKeyword":false,"controllersAfterExecute":[{"instance":-23,"index":0},{"instance":-23,"index":15}],"_LightData":[0,4294967295]})");
        count=129;
        assert(probe.ActorResult(nullptr).find(R"("controllersAfterExecute":null)")!=std::string::npos);
    }
    static void Discovery() {
        ULONGLONG next{};
        int scans{};
        for (ULONGLONG ms=1; ms<90000; ms+=12) {
            if (!NativePerformance::DiscoveryDue(ms,next,true)) continue;
            ++scans;
            next=ms+500;
        }
        assert(scans==1);
        assert(!NativePerformance::DiscoveryDue(500,next,false));
        assert(NativePerformance::DiscoveryDue(501,next,false));
        assert(NativePerformance::DiscoveryDue(800,0,true));
    }
    using Vec = NativePerformance::Vec;
    inline static Vec pos{2,3,4};
    inline static StageProjection projection{};
    inline static bool alive=true;
    inline static int pins{}, moves{};
    static void* Method(const char* s) {return const_cast<char*>(s);}
    inline static bool sourceActive=false;
    inline static int count=1, axes=7;
    inline static float weight=1.f;
    inline static Vec delta{0,0,-.1f};
    inline static NativePerformance::FocusSource source{&sourceActive,1.f};
    static void* Invoke(void* m,void* obj,void** args,void**) {
        std::string_view key(static_cast<char*>(m));
        if (key=="go" || key=="world" || key=="active") return obj;
        if (key=="source") return &source;
        if (key=="count") return &count;
        if (key=="axes") return &axes;
        if (key=="weight") return &weight;
        if (key=="delta") return &delta;
        if (key=="alive") return &alive;
        if (key=="pos") return &pos;
        if (key=="move") {++moves;std::memcpy(pos.data(),args[0],sizeof(pos));return nullptr;}
        if (key=="projection") return &projection;
        if (key=="project") {std::memcpy(projection.data(),args[0],sizeof(projection));return nullptr;}
        if (key=="get_value") return obj;
        assert(key=="set_value");
        *static_cast<float*>(obj)=*static_cast<float*>(args[0]);
        return nullptr;
    }
    static void Run() {
        ActorReadback();
        static NativePerformance p;
        UnityIl2CppBridge il;
        il.gcTarget=il.objectUnbox=[](void* v){return v;};
        il.gcNew=[](void* v,bool){++pins;return v;};
        il.gcFree=[](void*){--pins;};
        il.runtimeInvoke=Invoke;
        il.classGetMethod=[](void*,const char* n,int){return Method(n);};
        p.objectAlive=Method("alive");
        p.cameraTransform=&pos;
        p.getPosition=Method("pos");
        p.setOutputPosition=Method("move");
        p.ShiftOutputHeight(il,&pos);
        assert(!moves && !p.SetCameraFine("cameraHeightCm",101) && !p.SetCameraFine("cameraBlur",NAN));
        assert(p.SetCameraFine("cameraHeightCm",-25));
        for(int i=0;i<600;++i) p.ShiftOutputHeight(il,&pos);
        assert(moves==1 && pos[1]==2.75f);
        p.RestoreOutputHeight(il);
        assert(pos[1]==3);
        p.ShiftOutputHeight(il,&pos);
        pos[1]=8;
        p.RestoreOutputHeight(il);
        assert(pos[1]==8);
        p.getProjection=Method("projection");
        p.setProjection=Method("project");
        p.resetProjection=Method("reset");
        p.liveLensAspect=2;
        p.liveLensSensorHeight=20;
        projection[0]=1; projection[5]=2; projection[11]=-1; projection[10]=-.8f;
        assert(p.SetCameraFine("cameraMagnification",1.25));
        for(float f:{20.f,40.f,20.f}) {
            p.UpdatePresetProjection(il,&projection,true,f,false,nullptr,2.f);
            assert(projection[0]==f/20*1.25f && projection[10]==-.8f);
        }
        assert(p.SetCameraFine("cameraFocusM",-.5) && p.SetCameraFine("cameraBlur",.6));
        assert(p.fine.Focus(3)==2.5f && p.fine.Focus(.2f)>.05f && std::isnan(p.fine.Focus(NAN)));
        auto& probe=p.lightingProbe;
        probe.bridge=&il;
        probe.classOf=il.gcTarget;
        float focus=3,spread=5;
        assert(probe.OverrideDepthValue(il,&focus,p.fine.Focus(focus)));
        assert(probe.OverrideDepthValue(il,&spread,spread*p.fine.spread,true));
        assert(pins==2 && focus==2.5f && spread==3.f);
        probe.RestoreDepthLease();
        assert(!pins && focus==3 && spread==5);
        p.ResetCameraFine();
        assert(!p.fine.heightCm && !p.fine.focusM && p.fine.spread==1 && p.fine.zoom==1);
        using N=NativePerformance;
        assert(N::ParseFocusAnchor(L"FocusedEye")==N::FocusAnchor::FocusedEye);
        assert(N::ParseFocusAnchor(L"HeadFace")==N::FocusAnchor::Eyes);
        auto geometry=[](Vec camera, N::Quat q, Vec expected){
            const auto v=N::NativeFocusedEye({0,0,0},q,camera);
            for(int i=0;i<3;++i) assert(std::abs(v[i]-expected[i])<1.e-5f);
        };
        geometry({0,0,2},{0,0,0,1},{-.05f,.05f,.09f});
        geometry({2,0,0},{0,0,0,1},{.05f,.05f,.09f});
        geometry({1,0,1.7320508f},{0,0,0,1},{0,.05f,.09f});
        geometry({-2,0,0},{0,1,0,0},{-.05f,.05f,-.09f});
        assert(std::isnan(N::NativeFocusedEye({0,0,0},{},{1,0,0})[0]));
        Vec marker{0,0,8}, parent{0,0,7}, eye{0,0,2};
        p.lightingProbe.depthCamera=&pos;
        p.getPosition=Method("world");
        il.mComponentGetGo=Method("go");
        p.focusObjectActive=Method("active");
        p.focusApi={Method("count"),Method("source"),Method("alive"),Method("alive"),
                    Method("axes"),Method("weight"),Method("delta")};
        p.currentCamera.position={0,0,0};
        p.currentCamera.rotation={0,0,0,1};
        p.cameraShot=0;
        auto& shot=p.shots.emplace_back();
        shot.focusTarget=&marker;
        shot.focusConstraint=&count;
        shot.focusConstraintSource=source.transform;
        shot.focusAnchor=NativePerformance::FocusAnchor::Eyes;
        shot.focusSlot=0;
        p.bindingValid=true;
        p.bound[0]=123;
        auto& actor=p.actors.emplace_back();
        actor.id=123;
        actor.eyes={&eye,&eye};
        auto check=[&](float expected){
            p.WritePresentation(il);
            assert(std::abs(p.sampledFocusDistance-expected)<.0001f);
        };
        check(1.9f);
        shot.relativeFocus=true;
        shot.focusReference=&parent;
        check(2.9f);
        delta[2]=.2f; check(3.2f);
        sourceActive=true; check(8); sourceActive=false;
        axes=3; check(8); axes=7;
        weight=.5f; check(8); weight=1;
        count=2; check(8); count=1;
        source.transform=&alive; check(8); source.transform=&sourceActive;
        p.bindingValid=false; check(8); p.bindingValid=true;
        p.bound[0]=0; check(8);
        p.lightingProbe.depthCamera=nullptr;
        puts("Constraint focus: inactive source, child animation, live offset, native fallback OK");
        puts("Camera fine: neutral, repeated render, external pose, lens cuts, focus + spread restoration OK");
    }
};
}
int main(){ GakuStage::CameraFineTest::Discovery();GakuStage::CameraFineTest::Run();}

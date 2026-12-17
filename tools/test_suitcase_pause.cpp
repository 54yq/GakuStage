#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <cstdio>

namespace GakuStage {
struct SuitcaseTest {
    using Props=NativeActorProps;
    using V=Props::Vec3;
    inline static V scale{1,1,1},local{},parent{1,2,-7},tmp{};
    inline static int writes{},frame{},clipCalls{},constraintCalls{};
    inline static double directorTime{};
    inline static float sampledTime{},handX{},boxX{};
    inline static V rail{1,1,1},grip{1,1,1},axis{.2f,.341f,0};
    inline static bool alive=true;
    static void* Id(const char* s){return const_cast<char*>(s);}
    static void* Invoke(void* m,void* obj,void** args,void**) {
        std::string_view key(static_cast<char*>(m));
        if(key=="visibility") return nullptr;
        if(key=="camera") return &parent;
        if(key=="frame") return &frame;
        if(key=="time") return &directorTime;
        if(key=="clip") {sampledTime=*static_cast<float*>(args[1]);++clipCalls;return nullptr;}
        if(key=="constraint") {boxX=handX;++constraintCalls;return nullptr;}
        if(key=="alive") return &alive;
        if(key=="local") return obj;
        if(key=="scale") return obj==&rail||obj==&grip?obj:&scale;
        if(key=="world" && (obj==&rail||obj==&grip)){
            for(int i=0;i<3;++i) tmp[i]=parent[i]+local[i]+(obj==&grip?axis[i]*rail[1]*scale[1]:0);
            return &tmp;
        }
        if(key=="point" || key=="world"){
            auto* v=key=="point"?static_cast<float*>(args[0]):local.data();
            for(int i=0;i<3;++i) tmp[i]=parent[i]+v[i];
            return &tmp;
        }
        ++writes;
        if(key=="setLocal") std::memcpy(obj,args[0],sizeof(V));
        else if(key=="setScale") std::memcpy(obj==&rail||obj==&grip?obj:scale.data(),args[0],sizeof(V));
        else {
            assert(key=="setWorld");
            for(int i=0;i<3;++i) local[i]=static_cast<float*>(args[0])[i]-parent[i];
        }
        return nullptr;
    }
    static void Run(){
        UnityIl2CppBridge il;
        il.runtimeInvoke=Invoke;
        il.gcTarget=il.objectUnbox=[](void* v){return v;};
        Props p;
        p.getPosition=Id("world");p.setPosition=Id("setWorld");
        p.getLocalPosition=Id("local");p.setLocalPosition=Id("setLocal");
        p.getLocalScale=Id("scale");p.setLocalScale=Id("setScale");
        p.transformPoint=Id("point");
        auto& box=p.props.emplace_back();
        box.actorId=42;box.visible=true;box.branch="Root_Hknesuitcase";
        auto& target=box.targets.emplace_back();
        target.suitcaseBase=&local;target.propTransform=&parent;
        target.clips.emplace_back();target.sampledClip=0;
        Props::Normalization n{{.1f,2,.4f},{.1f,0,.4f},1.055125f,nullptr,true};
        const V point{1.2f,3,-7.3f};
        assert(Props::Near(Props::AuthoredSource(point,n,false),point));
        assert(Props::Near(Props::AuthoredSource(Props::MapBox(point,n),n,true),point));
        p.FinishSuitcase(il,0,41,n);
        p.FinishSuitcase(il,1,42,n);
        box.branch="Root_Stage";
        p.FinishSuitcase(il,0,42,n);
        assert(!writes);
        box.branch="Root_Hknesuitcase";
        for(float f:{1.055125f,.91f,1.038798f}){
            n.factor=f;
            for(int frame=0;frame<300;++frame) {
                parent[0]=frame*.01f;
                if(frame==80)scale={1,1,1};
                if(frame%3==1){local[2]+=.002f;scale[0]+=.001f;}
                p.FinishSuitcase(il,0,42,n);
                assert(Props::Near(scale,{f,f,f}));
                V expected=Props::MapBox(parent,n);
                for(int i=0;i<3;++i)assert(std::abs(parent[i]+local[i]-expected[i])<1e-5f);
                int count=writes;
                p.FinishSuitcase(il,0,42,n);
                assert(count==writes);
            }
        }
        n.factor=1;
        p.FinishSuitcase(il,0,42,n);
        assert(Props::Near(local,{}) && Props::Near(scale,{1,1,1}));
        target.rail=&rail;target.grip=&grip;
        parent={.004902f,2.750302f,-6.970104f};
        for(float f:{1.130097f,.95f,1.055125f}) {
            n.factor=f;
            for(int k=0;k<100;++k) {
                axis={.2f*std::sin(k*.1f),.351f,.04f};
                p.FinishSuitcase(il,0,42,n);
                auto mapped=Props::MapBox(parent,n);
                assert(std::abs(local[1])<.00001f);
                for(int j=0;j<3;++j)
                    assert(std::abs(parent[j]+local[j]+axis[j]*rail[1]*f-mapped[j]-axis[j]*f)<.00001f);
                assert(std::abs(rail[1]*grip[1]-1)<.00001f);
            }
        }
        n.factor=1;p.FinishSuitcase(il,0,42,n);
        assert(Props::Near(local,{}) && rail[1]==1 && grip[1]==1);
        puts("Raised deck: tilt, wheel origin, grip XYZ and release OK");
        static NativePerformance perf;
        perf.objectAlive=Id("alive");
        perf.readScalePivot=Id("local");perf.writeScalePivot=Id("setLocal");
        V root{1,2,3},move{1,0,-7},hips{1,1,-7};
        auto& a=perf.actors.emplace_back();
        a.id=perf.bound[0]=42;a.root=&root;a.movementRoot=&move;a.seatPelvis=&hips;a.controller=&root;
        perf.PausedTranslations(il,true);
        const int before=writes;
        for(int i=0;i<300;++i)perf.PausedTranslations(il,false);
        assert(writes==before);
        root=move=hips={};
        perf.PausedTranslations(il,false,&parent);
        assert(writes==before);
        perf.PausedTranslations(il,false,&root);
        assert(writes==before+3 && root[1]==2 && move[2]==-7 && hips[1]==1);
        hips[2]=5;
        perf.PausedTranslations(il,true);
        hips[2]=0;
        perf.PausedTranslations(il,false);
        assert(hips[2]==5);
        V reference{};
        auto& lease=perf.engineScales[0];
        perf.actorProportionEnabled[0]=true;
        perf.getBoneLocalScale=Id("scale");perf.setBoneLocalScale=Id("setScale");
        lease.proportionBone=&reference;lease.id=42;lease.pivotOwned=true;
        lease.writtenBoneScale={1.055125f,1.055125f,1.055125f};
        lease.pivotWritten={.025f,0,.401f};
        perf.PausedTranslations(il,true);
        for(int frame=0;frame<300;++frame){
            reference={};scale={1,1,1};
            perf.PausedTranslations(il,false,&root);
            assert(reference==lease.pivotWritten && scale==lease.writtenBoneScale);
            int count=writes;
            perf.PausedTranslations(il,false,&root);
            assert(count==writes);
        }
        for (bool suitcase:{false,true}) {
            perf.suitcaseStage=suitcase; perf.engineTransport.running=true; perf.proportionTime=51.;
            hips=move={7.8f,0,-4.f};
            perf.RecordDisplayedPose(il);
            hips[0]+=1.f;move[2]-=.6f;
            perf.EnterPausedPose(il,51.016);
            perf.engineTransport.running=false;
            perf.PausedTranslations(il,false);
            assert(hips[0]==7.8f && move[2]==-4.f);
            hips[0]=3.f;perf.EnterPausedPose(il,54.);
            perf.PausedTranslations(il,false);assert(hips[0]==3.f);
        }
        puts("Pause holds displayed translations across intermediate native reset; stale frame rejected");
        lease={};
        perf.ReleaseEngineCast(il);
        hips[2]=1;
        perf.PausedTranslations(il,false);
        assert(hips[2]==1);
        // The stage clock can repeat while the native hand advances. Drive
        // the real Tick -> canvas -> clip -> constraint sequence, twice per frame.
        il.mCameraMain=Id("camera");
        perf.bindingValid=perf.engineLive=true;
        perf.actorDirector=&root;
        perf.engineTransport.started=perf.engineTransport.running=true;
        perf.engineTransport.time=Id("time");
        perf.faceProbeFrame=Id("frame");
        perf.canvasUpdateTarget=&root;
        perf.canvasPoseChecks=1;
        auto& props=perf.actorProps;
        props.sample=Id("clip");props.lateUpdate=Id("constraint");
        auto& item=props.props.emplace_back();
        item.branch="Root_Atbmspeaker";item.actorId=42;item.proxy=&root;item.visible=true;
        auto& dst=item.targets.emplace_back();
        dst.constraint=&root;dst.sampledClip=0;
        auto& clip=dst.clips.emplace_back();
        clip.start=clip.clipIn=0.;clip.end=150.;clip.speed=1.;clip.animation=&root;
        auto tick=[&](double t){perf.TickActorProps(il,true,allActorSlotsEnabled,t);};
        tick(0.);
        assert(clipCalls==1 && constraintCalls==1);
        for(frame=1;frame<=180;++frame) {
            directorTime=frame/90.;
            tick((frame/3)*3/90.);
            handX=frame*.02f;
            perf.PoseBoundary(il,nullptr);
            perf.PoseBoundary(il,nullptr);
            assert(boxX==handX && std::abs(sampledTime-directorTime)<1e-6);
            assert(clipCalls==1+frame && constraintCalls==clipCalls);
        }
        perf.engineTransport.running=false;
        directorTime=47.455;tick(47.455);perf.FlushPoseProp(il,frame);
        assert(clipCalls==182 && std::abs(sampledTime-47.455)<1e-5);
        perf.engineTransport.running=true;
        ++frame;tick(1.452);perf.FlushPoseProp(il,frame);
        assert(std::abs(sampledTime-1.452)<1e-5);
        perf.canvasUpdateTarget=nullptr;
        ++frame;directorTime=2.;tick(2.01);
        assert(sampledTime==2.f);
        perf.engineLive=false;
        tick(2.12);assert(std::abs(sampledTime-2.12)<1e-5);
        perf.ReleaseEngineCast(il);perf.FlushPoseProp(il,++frame);
        assert(clipCalls==185 && constraintCalls==185);
        // A second-slot-only cast must follow the director even with slot zero empty.
        perf.engineLive=perf.engineTransport.started=perf.engineTransport.running=true;
        perf.canvasUpdateTarget=&root;
        perf.bound={0,42,0};
        item.slot=1;
        directorTime=3.;
        ++frame;tick(3.1);
        assert(sampledTime==3.f);
        ++frame;tick(3.1);directorTime=3.045;
        perf.FlushPoseProp(il,frame);
        assert(std::abs(sampledTime-3.045)<1e-5);
        // A held request must not attach to a replacement cast.
        const int beforeSwap=clipCalls;
        ++frame;tick(3.1);perf.bound[1]=43;perf.FlushPoseProp(il,frame);
        assert(clipCalls==beforeSwap);
        perf.bound[1]=42;
        // Consecutive HIF motions share a local director but not their clip ranges.
        const double len=22.03333282470703;
        clip.start=2*len;clip.end=3*len;clip.clipIn=.25;clip.speed=.5;
        directorTime=1.;
        ++frame;perf.TickActorProps(il,true,allActorSlotsEnabled,2*len+1.02,2*len,len);
        assert(std::abs(sampledTime-.75)<1e-5);
        ++frame;perf.TickActorProps(il,true,allActorSlotsEnabled,2*len+1.02,2*len,len);
        directorTime=1.04;perf.FlushPoseProp(il,frame);
        assert(std::abs(sampledTime-.77)<1e-5);
        perf.TickActorProps(il,true,allActorSlotsEnabled,2*len+1.1,2*len,len,true);
        assert(std::abs(sampledTime-.8)<1e-5);
        directorTime=len;
        assert(perf.PropPoseTime(il,3*len-.01)==3*len-.01);
        // Two props, two different actors and two canvas callbacks in the same frame.
        clip.start=clip.clipIn=0.;clip.end=150.;clip.speed=1.;
        auto second=item;second.slot=0;second.actorId=43;second.branch="Root_Microphone";
        props.props.push_back(second);
        auto other=perf.actors.front();other.id=43;perf.actors.push_back(other);
        perf.bound[0]=43;
        ++frame;directorTime=4.;tick(4.);
        assert(props.Sampled()==2);
        const int startCount=clipCalls;
        ++frame;tick(4.);directorTime=4.01;
        perf.FlushPoseProp(il,frame);perf.FlushPoseProp(il,frame);
        assert(clipCalls==startCount+2 && constraintCalls==clipCalls);
        assert(std::abs(sampledTime-4.01)<1e-5);
        props.props[0].targets[0].clips[0].end=4.02;
        props.setActive=Id("visibility");
        ++frame;tick(4.03);directorTime=4.03;perf.FlushPoseProp(il,frame);
        assert(props.Sampled()==1 && !props.props[0].visible &&
            props.props[0].targets[0].activeClip==SIZE_MAX);
        perf.canvasUpdateTarget=nullptr;
        perf.ReleaseEngineCast(il);
        puts("Shared props: slot 2 alone, cast replacement, HIF offsets, clip speed, two actors and clip exit OK");
        puts("Prop sync: 180 moving frames, repeated audio time, two canvas calls, pause, seek, fallback and release OK");
        puts("Suitcase: scoped pivot/late scale/900 samples/restore OK. Pause: hold/seek/release OK.");
    }
};
}
int main(){GakuStage::SuitcaseTest::Run();}

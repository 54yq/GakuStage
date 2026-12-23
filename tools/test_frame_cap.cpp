#include "../src/StageFrameCap.hpp"
#include <cassert>
#include <iostream>
struct MockPipeline {
 int filter=1;
 float scale=1.2f,sharp=.8f;
 unsigned char custom=0;
 bool fail=false;
 void* classGetMethod(void*,const char* name,int){
    if(strstr(name,"renderScale"))return &scale;
    if(strstr(name,"Filter"))return &filter;
    if(strstr(name,"Override"))return &custom;
    return &sharp;
 }
 template<class T>T ReadValue(void* p,void*,T){return *static_cast<T*>(p);}
 bool InvokeSetter(void* p,void*,void** args){
    if(fail&&p==&scale)return false;
    memcpy(p,*args,p==&custom?1:4);return true;
 }
 void* gcNew(void* p,bool){return p;}
 void* gcTarget(void* p){return p;}
 void gcFree(void*){}
};
struct Mock {
 int rate=144,vs=1;
 int rateWrites{};
 bool block=false;
 void* FindClass(const char*,const char*){return this;}
 void* classGetMethod(void*,const char* name,int){return (void*)name;}
 void* objectUnbox(void* p){return p;}
 void* Invoke(void* method,void*,void** args=nullptr){
    bool sync=strstr((char*)method,"Sync")!=nullptr;
    auto p=sync?&vs:&rate;
    if(args && !sync)++rateWrites;
    if(args && (sync || !block))*p=*(int*)args[0];
    return p;
 }
};
namespace GakuStage {
struct OfflineClockTest {
 static inline float step{};
 static void Bind(StageFrameCap& cap){
    cap.capture.get=[](){return step;};
    cap.capture.set=[](float value){step=value;};
 }
};
}
int main(int argc,char** argv){
 assert(argc==2);
 auto dir=std::filesystem::path(argv[1]) / std::to_string(GetTickCount64()) / "plugins";
 GakuStage::StageFrameCap c,d;
 Mock m;
 {
    MockPipeline u;
    GakuStage::StageFsr cfg{2,30};
    GakuStage::StageFsr::Runtime r;
    assert(r.Apply(u,&u,&u,cfg,3));
    assert(u.filter==3&&u.custom&&u.sharp==.3f&&u.scale==2.f/3);
    u.sharp=.9f;
    assert(r.Release(u)&&u.sharp==.9f&&u.filter==1&&u.scale==1.2f&&!u.custom);
    u.fail=true;
    assert(!r.Apply(u,&u,&u,cfg,3)&&!r.pin&&!u.custom&&u.filter==1&&u.sharp==.9f);
    c.Load(dir/"fsr");c.fsr=cfg;assert(!c.Save("60"));d.Load(dir/"fsr");
    assert(d.fsr.preset==2&&d.fsr.sharp==30);
    GakuMotion::jsonlite::Value patch;
    std::string error;
    for(int mode:{1,2}){
        assert(GakuMotion::jsonlite::ParseText(std::string("{\"ssaa\":")+std::to_string(mode)+"}",patch,error));
        assert(!c.Save("60",&patch));d.Load(dir/"fsr");
        cfg=d.fsr;
        assert(!cfg.preset&&cfg.ssaa==mode&&cfg.Key(false,false)<0);
        r.key=cfg.Key(true,false);
        assert(r.key==cfg.Key(true,true));
        u.fail=false;
        assert(r.ApplySamples(u,&u,&u,cfg.SampleScale()));
        r.status="readback";
        assert(r.SampleReady(cfg)&&u.scale==(mode==2?2.f:1.5f)&&u.filter==0&&!u.custom&&u.sharp==.9f);
        if(mode==2)u.scale=.85f;
        assert(r.Release(u)&&u.filter==1&&u.scale==(mode==2?.85f:1.2f));
        u.fail=true;
        assert(!r.ApplySamples(u,&u,&u,cfg.SampleScale())&&!r.pin&&u.filter==1);
    }
    assert(GakuMotion::jsonlite::ParseText(R"({"fsr":1})",patch,error));
    assert(!c.Save("60",&patch)&&!c.fsr.ssaa&&c.fsr.Key(true,true)==-2);
    assert(GakuMotion::jsonlite::ParseText(R"({"ssaa":3})",patch,error)&&c.Save("60",&patch));
 }
 {
    Mock probe;
    GakuStage::StageFrameCap cap;
    GakuStage::OfflineClockTest::Bind(cap);
    assert(!cap.BeginOffline(90));
    assert(cap.BeginOffline(120));
    assert(cap.CaptureStep()==1.f/120);
    cap.Tick(probe,false,1);
    assert(!cap.CaptureStep());
    assert(cap.BeginOffline(60));
    cap.Tick(probe,true,10,false,true);
    assert(cap.CaptureStep()==1.f/60 && probe.rate==240 && !probe.vs);
    cap.Tick(probe,true,20);
    assert(!cap.CaptureStep() && probe.rate==60);
    cap.Tick(probe,false,30);
    assert(probe.rate==144 && probe.vs==1);
 }
 c.Load(dir);
 assert(c.physics.mode==2&&c.physics.Gain()==1.f);
 {
    auto cfg=GakuStage::StageConfigDirectory(dir)/"FrameRate.json";
    std::filesystem::create_directories(cfg.parent_path());
    std::ofstream(cfg)<<R"({"mode":"144","physics":0,"wind":2,"percent":85,"hz":90})";
    d.Load(dir);
    assert(d.physics.mode==2&&d.physics.percent==85&&d.physics.hz==90);
    Mock screen;
    d.Tick(screen,true,1,true);
    assert(screen.rate==144);
    GakuMotion::jsonlite::Value ceiling;std::string err;
    assert(GakuMotion::jsonlite::ParseText(R"({"physics":3})",ceiling,err));
    assert(!d.Save("120",&ceiling));d.Load(dir);
    d.Tick(screen,true,2,true);
    assert(screen.rate==120&&d.physics.mode==3&&d.physics.percent==85);
    d.Tick(screen,false,3);assert(screen.rate==144);
 }
 c.Tick(m,false,1); assert(m.rate==144 && m.vs==1);
 assert(c.Tick(m,true,1)==0 && m.rate==144);
 GakuMotion::jsonlite::Value settings;
 std::string error;
 assert(GakuMotion::jsonlite::ParseText(R"({"physics":1,"hz":120,"wind":2,"percent":150,"interpolate":false,"warm":false})",settings,error));
 assert(!c.Save("165",&settings));d.Load(dir);
 assert(d.physics.hz==120&&d.physics.mode==1&&!d.physics.warm&&!d.physics.interpolate&&d.physics.Gain()==1.5f);
 assert(GakuMotion::jsonlite::ParseText(R"({"percent":201})",settings,error));
 assert(c.Save("120",&settings));assert(c.physics.percent==150);
 assert(!c.Save("165"));c.Tick(m,true,1);assert(m.rate==165);
 c.Tick(m,true,1,true);assert(m.rate==60);
 assert(!c.Save("60"));c.Tick(m,true,1);
 c.Tick(m,true,2); assert(m.rate==60 && !m.vs);
 assert(!c.Save("30")); d.Load(dir);assert(d.Status()==c.Status());
 c.Tick(m,true,3);assert(m.rate==30);
 assert(c.Save("unlimited"));c.Tick(m,true,4);assert(m.rate==30);
 auto file=GakuStage::StageConfigDirectory(dir)/"FrameRate.json";
 std::ofstream(file)<<R"({"mode":"unlimited"})";
 d.Load(dir);assert(d.Status().find("60")!=std::string::npos);
 std::string migrated;std::ifstream(file)>>migrated;assert(migrated.find(R"("mode":"60")")!=std::string::npos);
 assert(!c.Save("game"));c.Tick(m,true,5);assert(m.rate==144 && m.vs==1);
 assert(c.Save("45"));assert(!c.Save("60")); m.block=true;
 assert(c.Tick(m,true,6)==60);
 auto writes=m.rateWrites;
 assert(c.Tick(m,true,600)==60 && m.rateWrites==writes);
 m.block=false;m.rate=170;assert(c.Tick(m,true,1200)==0 && m.rate==60);
 m.rate=170;writes=m.rateWrites;
 assert(c.Tick(m,true,1800)==60 && m.rateWrites==writes);
 assert(c.Tick(m,true,2400)==60 && m.rateWrites==writes);
 m.rate=60;assert(c.Tick(m,true,3000)==0);
 m.rate=90;c.Tick(m,false,3600);assert(m.rate==90 && m.vs==1);
 for(int rate:{30,60}){
    c.Pace(0);c.Pace(rate);
    auto start=std::chrono::steady_clock::now();
    for(int i=0;i<rate;i++)c.Pace(rate);
    auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    std::cerr<<rate<<" frames "<<elapsed<<" ms\n";
    assert(elapsed>=999 && elapsed<1010);
 }
}

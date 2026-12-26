#include "../src/GakuStagePlugin.cpp"
#include <iostream>
#include <cassert>
using namespace GakuStage;
int wmain(int argc,wchar_t** argv) {
    assert(argc==2);
    {
        int last = -1;
        auto stale = [&](int target, int frame, bool wrong=false, bool continuous=true, double fps=30.) {
            return NativeBackgroundMovies::FrameStale(target,frame,last,wrong,continuous,fps);
        };
        assert(!stale(37,37,false,false));
        for(int i=38;i<=54;++i) assert(!stale(i,i-3));
        assert(!stale(55,-1) && !stale(56,51) && stale(57,51));
        assert(stale(58,57,true) && last==-1);
        assert(stale(59,-1,false,false));
        assert(!stale(139,136) && !stale(395,392));
        assert(stale(396,399));
        assert(!stale(110,100,false,true,60.) && stale(111,100,false,true,60.));
    }
    {
        using Channels=external::EnvironmentalChannels;
        Channels lease;
        Channels::Sample force{};
        for(size_t i=0;i<force.size();++i) force[i]=float(i+1);
        auto original=force;
        assert(lease.Filter(force) && force==Channels::Sample{});
        assert(!lease.Filter(force));
        force[6]=.3f;
        assert(lease.Filter(force));
        force[0]=-.25f;
        assert(lease.Restore(force));
        original[6]=.3f;
        original[0]=-.25f;
        assert(force==original);
        force[7]=NAN;
        assert(!lease.Filter(force) && force[6]==.3f);
        Value perf; std::string err;
        assert(GakuMotion::jsonlite::ParseText(R"({"sceneForces":{"windDirection":{"x":1},"windPower":0.35,"globalForce":{"y":-0.02}}})",perf,err));
        Channels::Sample target{}, calm{};
        assert(Channels::Preset(perf,target) && target[3]==1 && target[6]==.35f && target[1]==-.02f);
        Channels bundle;
        assert(bundle.Filter(calm,target) && calm==target);
        assert(!bundle.Filter(calm,target));
        calm[3]=-.5f;
        assert(bundle.Restore(calm,target) && calm[3]==-.5f && calm[6]==0 && calm[1]==0);
        assert(GakuMotion::jsonlite::ParseText(R"({"sceneForces":{"windPower":1000}})",perf,err));
        assert(!Channels::Preset(perf,target));
    }
    {
        auto angle=[](float z){
            return external::SkirtContact::Required({0,0,.14f},{0,0,1},{0,-1,0},{0,0,0},{0,-.35f,z},.4f,.4f);
        };
        assert(angle(0)==0 && angle(-.2f)==0 && angle(.2f)>.3f && angle(.2f)<angle(.3f));
    }
    {
        external::Tracks t;
        t.bodies.resize(10);
        for(auto& body:t.bodies) body.clip.root_positions.push_back({});
        t.authoredLayout=true; t.ArrangeUnregistered(); assert(!t.autoLayout);
        t.authoredLayout=false; t.absolute=true; t.ArrangeUnregistered(); assert(!t.autoLayout);
        t.absolute=false; t.bodies[4].clip.root_positions.front().x=1.f;
        t.ArrangeUnregistered(); assert(!t.autoLayout);
        t.bodies[4].clip.root_positions.front().x=0.f;
        t.ArrangeUnregistered(); assert(t.autoLayout && t.offsets[0].x==0.f);
        for(size_t i=1;i<10;++i) for(size_t j=0;j<i;++j)
            assert(external::SkirtContact::Length(t.offsets[i]-t.offsets[j])>1.4f);
    }
    auto& packages=State().packages;
    packages.Init(argv[1],{});
    State().pluginsDir=argv[1];
    auto path=packages.Asset(meni::bundle,"stage.json");
    assert(!path.empty());
    assert(packages.Asset(meni::bundle,"../stage.json").empty());
    assert(packages.Asset(meni::bundle,"Scenes/../../outside").empty());
    assert(packages.Resolve("a/Scenes/../bad.bundle").empty());
    auto catalog=packages.Snapshot();
    Value doc; std::string err;
    assert(GakuMotion::jsonlite::ParseText(catalog.c_str(),doc,err));
    assert(doc.BoolPath("meniScene",false) && doc.Find("library"));
    bool foundMeni=false;
    for(const auto& p:doc.Find("library")->arrayItems){
        const auto id=p.StringPath("id","");
        if(id=="meni-shuki-rush")foundMeni=true;
        if(id=="meni-shuki-rush" || id=="sample-timeline" || id=="sample-profile" || id=="vmd-result"){
            std::cout<<id<<" "<<p.StringPath("availability","")<<" "<<p.StringPath("missing","")<<"\n";
            assert(p.StringPath("availability","")=="ready");
        }
    }
    assert(foundMeni);
    {
        // Only create synthetic manifests in the test's private temporary directory.
        auto dir=std::filesystem::temp_directory_path()/("stage-pkg-"+std::to_string(GetCurrentProcessId()));
        assert(std::filesystem::create_directory(dir));
        auto folder=dir/"GakuStage/ExternalStage/demo";
        std::filesystem::create_directories(folder/"Scenes");
        ExternalPackages library;
        library.Init(dir.wstring(),{});
        auto check=[&](const char* expected,const std::string& missing=""){
            Value state;
            assert(GakuMotion::jsonlite::ParseText(library.Snapshot().c_str(),state,err));
            assert(state.StringPath("library.0.availability","")==expected);
            assert(state.StringPath("library.0.missing","")==missing);
            return state.BoolPath("meniScene",false);
        };
        std::ofstream(folder/"stage.json")<<"{";
        assert(!check("invalid"));
        std::ofstream(folder/"stage.json")<<R"({"version":1,"scene":"Scenes/a.bundle","performance":{"motion7":"Motions/solo.gkclip"}})";
        check("missingScene","Scenes/a.bundle");
        std::ofstream(folder/"Scenes/a.bundle",std::ios::binary).write("UnityFS",8);
        check("missingTracks","Motions/solo.gkclip");
        std::ofstream(folder/"stage.json")<<R"({"version":1,"scene":"Scenes/a.bundle"})";
        check("scene");
        std::ofstream(folder.parent_path()/meni::bundle,std::ios::binary).write("UnityFS",8);
        assert(check("scene"));
        for(auto p:{folder.parent_path()/meni::bundle,folder/"stage.json",folder/"Scenes/a.bundle",
                    folder/"Scenes",folder,folder.parent_path(),dir/"GakuStage",dir})
            assert(std::filesystem::remove(p));
    }
    Value manifest;
    assert(GakuMotion::jsonlite::ParseFile(external::MotionPathToUtf8(path),manifest,err));
    assert(ResolveBundleFullPath(meni::bundle)==external::MotionPathToUtf8(path.parent_path()/"Scenes"/meni::bundle));
    {
        auto show=std::make_unique<external::Show>();
        show->actors.resize(3);
        show->actors[0].id=-23;show->actors[1].id=42;show->actors[2].id=56;
        auto apply=[&](const char* s){
            GakuMotion::jsonlite::Value data;std::string err;
            return GakuMotion::jsonlite::ParseText(s,data,err)&&show->SetCast(data);
        };
        assert(apply(R"({"actor0":42,"actor9":-23})"));
        assert(show->ActorIndex(0)==1 && show->SlotFor(0)==9 && show->SlotFor(2)==size_t(-1));
        assert(!apply(R"({"actor0":42,"actor1":42})") && !apply(R"({"actor1":123})"));
        assert(show->ActorIndex(9)==0 && apply(R"({"automatic":true})") && show->ActorIndex(0)==0);
        assert(show->BeamAt(0)[0]==0 && show->BeamAt(202)[0]>0);
    }
    external::Tracks tracks;
    auto perf=manifest.Find("performance");
    assert(perf && tracks.Load(packages,meni::bundle,*perf));
    assert(tracks.bodies.size()==10 && !tracks.camera.frames.empty());
    assert(std::abs(tracks.formation[1].x-1.189669f)<.00001f && std::abs(tracks.formation[1].z+1.229215f)<.00001f);
    assert(std::abs(tracks.formation[2].x-.81919f)<.00001f && std::abs(tracks.formation[2].z+.848234f)<.00001f);
    for(size_t i=0;i<10;i++){
        assert(std::abs(tracks.formation[i].x-external::origins[i].x)<.00001f);
        assert(std::abs(tracks.formation[i].z-external::origins[i].z)<.00001f);
        auto& body=tracks.bodies[i];
        auto plan=external::FaceBinding::Bind(body.clip.blendshape_names,{"b_mouth.mouth_024","b_mouth.mouth_025","b_mouth.mouth_021","b_mouth.mouth_023","b_mouth.extra"});
        assert(plan.size()==5 && !plan.back().Mapped());
        for(int k=0;k<4;k++){
            assert(plan[k].Mapped());
            float peak=0;
            for(int f=0;f<body.clip.total_frames;f++) peak=std::max(peak,plan[k].Sample(body.clip,float(f)));
            const bool silentA=k==0 && (i==4||i==5||i==7);
            assert(silentA?peak==0:peak>5 && peak<=100);
        }
        assert(body.place==i+1);
        std::cout<<body.place<<" "<<body.clip.total_frames<<" frames, morphs="<<body.clip.blendshape_names.size()<<"\n";
    }
    for(int i=0;i<=5011;i++){
        external::CameraFrame f;
        assert(tracks.camera.Sample(i/30.f,f));
        assert(external::CameraFinite(f.position));
        auto p=meni::StagePosition({},float(i));
        assert(external::CameraFinite(p));
    }
    RoarAudio wav;
    assert(wav.Open(tracks.wav));
    assert(wav.Seek(60) && std::abs(wav.Position()-60)<.001);
    assert(wav.Seek(0));
    std::cout<<"duration="<<tracks.duration<<" catalog bytes="<<catalog.size()<<" camera frames="<<tracks.camera.frames.size()<<"\n";
    std::vector<char> response(1024*1024);
    auto call=[&](const char* method,const std::string& body) {
        uint32_t needed=0;
        assert(InvokeStageTestTool((void*)method,body.c_str(),uint32_t(response.size()),response.data(),&needed)==GAKU_OK);
        Value reply;
        if(!GakuMotion::jsonlite::ParseText(response.data(),reply,err)){std::cerr<<err;abort();}
        if(!reply.BoolPath("ok",false)) std::cerr<<response.data()<<std::endl;
        assert(reply.BoolPath("ok",false));
    };
    call("stage.external.playPackage",R"({"fileName":"meni-shuki-rush-scene.bundle"})");
    assert(StageActorRuntime::Delta(-1)==0 && StageActorRuntime::Delta(.3)==.05f);
    assert(StageActorRuntime::Delta(.01)==.01f && StageActorRuntime::Delta(NAN)==0);
    StageSwingTime clock;
    assert(clock.Delta(1.,false,false)==0);
    assert(clock.Delta(1.01,false,false)==.01f);
    assert(clock.Delta(1.01,false,false)==0);
    assert(clock.Delta(2.,true,false)==0);
    assert(clock.Delta(2.01,false,false)==.01f);
    assert(clock.Delta(70.,false,true)==0);
    assert(clock.Delta(69.,false,false)==0);
    clock.CastChanged();
    assert(clock.Delta(69.01,false,false)==0);
    assert(StageActorRuntime::Hold(false,true));
    assert(!StageActorRuntime::Hold(true,true));
    assert(!StageActorRuntime::Hold(false,false));
    assert(State().show.tracks && State().show.tracks->bodies.size()==10 && State().autoStartExternal);
    State().mountStatus=GAKU_STAGE_STATUS_LOADED;
    call("stage.external.transport",R"({"operation":"seek","seconds":166.5})");
    assert(State().timeSeconds==166.5f);
    call("stage.external.cues","{}");
    assert(GakuMotion::jsonlite::ParseText(State().show.CueJson().c_str(),doc,err));
    assert(State().show.SetCues(*doc.Find("cues")));
    auto& show=State().show;
    call("stage.external.lighting","{}");
    {
        auto& layers=show.reflections;
        layers.targets.resize(3);
        layers.targets[0].floor=layers.targets[1].floor=true;
        layers.targets[0].name="ground";
        call("stage.external.materials",R"({"stageId":"meni-shuki-rush-scene.bundle"})");
        call("stage.external.materialStatus",R"({"stageId":"meni-shuki-rush-scene.bundle","index":0,"name":"ground","mode":1})");
        assert(!layers.targets[0].value.mode);
        layers.targets[2].texture=&show;
        auto edit=[&](const char* data){return GakuMotion::jsonlite::ParseText(data,doc,err)&&layers.Edit(doc);};
        assert(!edit(R"({"index":0,"name":"wrong","mode":1})"));
        assert(!edit(R"({"index":0,"name":"ground","mode":2})"));
        assert(!edit(R"({"index":0,"name":"ground","mode":3,"source":1})"));
        assert(edit(R"({"index":0,"name":"ground","mode":3,"source":2,"gain":250,"floors":true})"));
        assert(layers.targets[1].value.gain==200 && layers.targets[2].value.mode==0);
        assert(GakuMotion::jsonlite::ParseText(layers.Json().c_str(),doc,err));
        assert(edit(R"({"reset":true})") && layers.targets[1].value.mode==0);
        using Layers=external::ReflectionLayers;
        auto& a=layers.targets[0];
        auto& b=layers.targets[1];
        a.nativeFloor=a.floor=true;
        a.key="/0:0:ground";
        b.name="ground";b.key="/1:0:ground";
        assert(!edit(R"({"index":0,"name":"ground","key":"/1:0:ground","floor":1})"));
        assert(!edit(R"({"index":0,"name":"ground","floor":0})"));
        assert(edit(R"({"index":1,"name":"ground","floor":1,"base":255,"brightness":220,"receive":200})"));
        assert(b.value.brightness==200 && b.value.base==255 && b.Receives() && b.NeedsPass());
        assert(Layers::Receiver(a)==-1.f && Layers::Receiver(b)==.375f);
        layers.timeline=&show;
        assert(!edit(R"({"index":0,"name":"ground","mode":2,"floors":true})"));
        assert(!a.value.mode && !b.value.mode);
        assert(edit(R"({"index":0,"name":"ground","mode":2})"));
        assert(edit(R"({"index":0,"name":"ground","rough":67,"floors":true})"));
        assert(a.value.mode==2 && !b.value.mode && b.value.rough==67 && b.value.base==255);
        assert(edit(R"({"index":1,"name":"ground","receive":0})") && !b.NeedsPass());
        assert(edit(R"({"index":1,"name":"ground","floor":0})") && !b.floor);
        b.overlay=false;
        assert(!edit(R"({"index":1,"name":"ground","mode":1})"));
        assert(!edit(R"({"index":1,"name":"ground","floor":1})"));
        assert(edit(R"({"index":1,"name":"ground","brightness":50})"));
        assert(edit(R"({"reset":true})") && a.floor && !b.floor && !a.NeedsPass() && !b.value.Tinted());
        layers.timeline=nullptr;
        auto tint=Layers::Multiply({.6f,.5f,.3f,.8f},0xff00ff,150);
        assert(std::abs(tint[0]-.9f)<.0001f && tint[1]==0 && tint[3]==.8f);
        assert(!Layers::Surface(1000,0) && !Layers::Surface(2980,0) && !Layers::Surface(2000,1) && Layers::Surface(2450,0));
        int ids[4]{};
        void *original=ids,*color=ids+1,*overlay=ids+2,*foreign=ids+3;
        std::vector<void*> slots{original};
        assert(Layers::Compose(slots,0,original,color,overlay,true,true,true));
        assert(slots.size()==3 && slots[1]==color && slots[2]==overlay);
        assert(Layers::Compose(slots,0,original,color,overlay,true,false,true));
        assert(slots.size()==2 && slots[0]==original && slots[1]==overlay);
        slots.push_back(foreign);
        assert(Layers::Compose(slots,0,original,color,overlay,true,false,false));
        assert(slots.size()==2 && slots[0]==original && slots[1]==foreign);
        assert(Layers::Compose(slots,0,original,color,nullptr,false,true,false) && slots[0]==color);
        assert(Layers::Compose(slots,0,original,color,nullptr,false,false,false) && slots[0]==original && slots[1]==foreign);
        slots[0]=foreign;
        assert(Layers::Compose(slots,0,original,color,nullptr,false,false,false) && slots[0]==foreign);
        assert(!Layers::Compose(slots,0,original,color,nullptr,false,true,false));
        auto p=external::Show::Project({1,2,3},{.5f,0,-.5f},.5f,-.39f);
        assert(p[0]==1.75f && p[1]==.5f && p[2]==2.25f && p[3]==-.39f);
        assert(external::Show::FootWeight(0)==.65f && external::Show::FootWeight(.3f)==0.f);
        assert(external::Show::FootWeight(.14f)>0.f && external::Show::FootWeight(.14f)<.65f);
        std::cout<<"Materials, slot ownership, projection and receiver isolation passed\n";
        layers.targets.clear();
    }
    auto light=show.lighting.Json();
    assert(GakuMotion::jsonlite::ParseText(light.c_str(),doc,err));
    assert(show.lighting.Load(doc) && show.lighting.Json()==light);
    std::cout<<"Ambient keys="<<show.lighting.keys.size()<<"\n";
    assert(GakuMotion::jsonlite::ParseText(R"({"keys":[]})",doc,err));
    assert(!show.lighting.Load(doc) && show.lighting.Json()==light);
    assert(GakuMotion::jsonlite::ParseText(show.CueJson().c_str(),doc,err));
    assert(show.HiddenAt(7,1353) && !show.HiddenAt(7,1700) && show.HiddenAt(10,1000));
    assert(show.HiddenAt(8,3368) && !show.HiddenAt(8,3451) && !show.HiddenAt(1,3368));
    assert(doc.Find("visibility")->Size()==3);
    const auto count=show.cues.size();
    external::Cue arc;
    arc.last=31; arc.endPosition={2,0,0}; arc.movement=external::Movement::Throw;
    auto mid=external::Show::SampleCue(arc,15);
    assert(mid.position.x==1 && mid.position.y==.5f);
    assert(external::Show::SampleCue(arc,30).position.y==0);
    assert(std::any_of(show.cues.begin(),show.cues.end(),[](auto& c){return c.movement==external::Movement::Handoff;}));
    std::cout<<"Place01 right attachment keys="<<tracks.bodies[0].hands[1].size()<<"\n";
    call("stage.external.cues",R"({"preview":true,"cues":[],"visibility":[{"first":0,"last":10},{"first":2,"last":3},{"first":4,"last":5}]})");
    assert(show.previewing && show.previewCues.empty() && show.HiddenAt(7,0) && !show.HiddenAt(7,10));
    assert(GakuMotion::jsonlite::ParseText(R"({"cues":[],"visibility":[]})",doc,err));
    assert(!show.EditTimeline(doc) && show.previewing && show.cues.size()==count);
    call("stage.external.cues",R"({"cancel":true})");
    assert(!show.previewing && !show.HiddenAt(7,0) && show.cues.size()==count);
    assert(GakuMotion::jsonlite::ParseText(show.Status(true,1).c_str(),doc,err));
    assert(doc.Find("motionSeconds")->Size()==10 && doc.FloatPath("cameraSeconds",0)>160);

    call("stage.external.transport",R"({"operation":"play","value":true})");
    assert(State().meniPlaying);
    call("stage.external.transport",R"({"operation":"seek","pause":true,"seconds":166.5})");
    assert(!State().meniPlaying);
    call("stage.external.transport",R"({"operation":"play","value":false})");
    assert(!State().meniPlaying && State().timeSeconds==166.5f);
    call("stage.external.transport",R"({"operation":"effects","shadows":true,"suppressCostumeShadow":false})");
    assert(State().contactShadowsEnabled && !State().show.suppressCostumeShadow);
    call("stage.external.transport",R"({"operation":"effects","shadows":false,"suppressCostumeShadow":true})");
    assert(!State().contactShadowsEnabled && State().show.suppressCostumeShadow && !State().meniPlaying);
    call("stage.external.transport",R"({"operation":"seek","seconds":40.480469})");
    assert(State().show.seek && !State().meniPlaying && std::abs(State().timeSeconds-40.480469f)<.0001f);
    call("stage.external.tracks",R"({"motion1":"Motions/Place08/motion.gkclip","keepPosition":true})");
    assert(!State().meniPlaying && std::abs(State().timeSeconds-40.480469f)<.0001f);
    call("stage.external.tracks",R"({"motion1":"Motions/Place08/motion.gkclip"})");
    assert(State().show.tracks->formation[7].z < -12.f);
    assert(State().show.tracks->bodies.size()==2 && State().show.tracks->bodies[0].clip.bones.empty());
    call("stage.unmount","{}");
    assert(!State().show.tracks);
    if(!packages.Resolve("vmd-result/Scenes/meni-shuki-rush-scene.bundle").empty()){
        call("stage.external.playPackage",R"({"fileName":"vmd-result/Scenes/meni-shuki-rush-scene.bundle"})");
        assert(State().show.tracks->bodies.size()==1 && !State().useMeniGeometry);
        assert(!show.example && show.cues.empty() && show.visibility.empty() && show.lighting.keys.size()==1);
        State().mountStatus=GAKU_STAGE_STATUS_LOADED;
        call("stage.external.transport",R"({"operation":"effects","shadowHeight":-125,"shadowDensity":88})");
        assert(show.shadowHeight==-100 && show.shadowDensity==88);
        call("stage.external.transport",R"({"operation":"duration","seconds":300})");
        assert(show.frameLimit==9000);
        assert(GakuMotion::jsonlite::ParseText(R"({"stageProps":[{"object":"Umbrella"}]})",doc,err));
        show.ReadProps(doc);
        assert(show.declaredProps.back()=="Umbrella");
        show.propNames={"StageProp_Box"};
        call("stage.external.cues",R"({"cues":[{"first":6000,"last":9000,"place":1,"prop":1,"anchor":2}],"visibility":[{"place":4,"first":6010,"last":6050}]})");
        assert(show.HiddenAt(4,6010) && !show.HiddenAt(4,6050) && !show.HiddenAt(7,1353));
        assert(show.RequiredSeconds()==300);
        assert(GakuMotion::jsonlite::ParseText(R"({"cues":[],"visibility":[{"place":1,"first":9000,"last":9001}]})",doc,err));
        assert(!show.EditTimeline(doc) && show.cues.size()==1);
        call("stage.external.cues",R"({"reset":true})");
        assert(show.cues.empty() && show.visibility.empty());
        call("stage.external.tracks",R"({"keepPosition":true})");
        assert(show.frameLimit==9000 && State().durationSeconds==300);
        std::cout<<"Generic 9000-frame timeline passed\n";
        call("stage.unmount","{}");
    }
    auto root=std::filesystem::path(argv[1])/"GakuStage/ExternalStage";
    if(std::filesystem::exists(root/"sample-timeline/stage.json")){
        call("stage.external.playPackage",R"({"fileName":"sample-timeline/Scenes/show.bundle"})");
        assert(State().show.tracks && State().show.tracks->director && State().show.tracks->directorName=="Main Director");
        State().mountStatus=GAKU_STAGE_STATUS_LOADED;
        assert(!show.example && show.customDuration==0);
        show.directorDuration=12;
        call("stage.external.transport",R"({"operation":"duration","seconds":12})");
        call("stage.external.cues",R"({"cues":[],"visibility":[{"first":0,"last":360,"place":3}]})");
        assert(show.HiddenAt(3,359) && !show.HiddenAt(3,360));
        show.directorDuration=0;
        call("stage.unmount","{}");
        call("stage.external.playPackage",R"({"fileName":"sample-profile/Scenes/show.bundle"})");
        assert(!State().show.tracks && !State().roarBundle.empty() && !State().performanceAudio.empty());
        assert(State().roarPlaying && State().externalAutoCast && State().performanceDuration==100);
        State().mountStatus=GAKU_STAGE_STATUS_LOADED;
        assert(show.frameLimit==3000 && show.propNames.empty());
        call("stage.external.cues",R"({"cues":[],"visibility":[{"place":1,"first":10,"last":110}]})");
        assert(show.HiddenAt(1,50));
        call("stage.external.lighting","{}");
        call("stage.unmount","{}");
        assert(!State().roarPlaying && State().roarBundle.empty());
        std::cout<<"Native profile and embedded director dispatch passed\n";
    }
    std::cout<<"PASS"<<std::endl;
}

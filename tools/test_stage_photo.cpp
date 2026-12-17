#include "../src/GakuStagePlugin.cpp"
#include <cassert>
namespace GakuStage {
struct MovieTest {
    static MovieReadback& Reader(StageMovie& m){return m.reader;}
    static unsigned Frames(StageMovie& m){return m.session ? m.session->write.load() : 0;}
    static auto Saved(StageMovie& m){return m.lastFile;}
};
struct PhotoTest {
    inline static bool busy{},failRead{};
    inline static int syncReads{},requests{},tokens[8]{};
    inline static void* delayed{};
    inline static int scaled{},blits{};
    inline static bool failBlit{},srgbWrite{};
    inline static unsigned scaledW{},scaledH{};
    inline static void* requestedTarget{};
    inline static const uint8_t* input{};
    inline static std::vector<uint8_t> footage;
    inline static bool gpuError{};
    inline static int arms{},cancels{},pins{},destroyed{},root,rt,other;
    inline static uint64_t ticket{};
    inline static void* active=&other;
    inline static unsigned dim=2,overrideHeight{};
    inline static uint8_t pattern[16]{255,0,0,255, 0,255,0,255, 0,0,255,255, 255,255,255,255};
    inline static uint8_t data[32+2560*1440*4]{};
    static bool Capture(const GakuHostApi&,GakuScreenshotServiceV1& s){
            if(busy)return false;
            s.structSize=sizeof(s);s.abiVersion=1;
            s.getCapabilities=[](void*,GakuScreenshotCapabilitiesV1* c)->GakuStatus{
                c->runtimeReady=1;c->windowWidth=c->windowHeight=2;return GAKU_OK;};
            s.armPresentCapture=[](void*,uint64_t t,uint32_t w,uint32_t h,uint32_t f)->GakuStatus{
                assert(w==2 && h==2 && f==GAKU_PIXEL_RGBA8_SRGB_TOPDOWN);++arms;ticket=t;return GAKU_OK;};
            s.cancelPresentCapture=[](void*)->GakuStatus{++cancels;return GAKU_OK;};
            s.consumePresentCapture=[](void*,uint64_t* t,void* dst,size_t n,GakuScreenshotFrameInfoV1* info,char*,uint32_t)->GakuStatus{
                assert(n==16);memcpy(dst,pattern,n);*t=ticket;
                info->width=info->height=2;info->rowPitch=8;return GAKU_OK;};
        return true;
    }
    static void Run(){
        StagePhoto p;
        static NativePerformance perf;
        UnityIl2CppBridge il;
        GakuHostApi host{};p.capture=Capture;
        auto tick=[&]{p.Tick(host,il,perf,"hkne001",true);};
        const auto plugins=std::filesystem::path(_wgetenv(L"TEMP"))/L"photo-test/plugins";
        auto request=[&](const char* json){
            GakuMotion::jsonlite::Value args;
            std::string err,result;
            assert(GakuMotion::jsonlite::ParseText(json,args,err));
            return p.Request(&args,plugins.wstring(),"hkne001",true,result);
        };
        using P=StagePhoto::Phase;
        assert(!request(R"({"op":"take"})")); tick();
        assert(p.phase==P::Waiting && arms==1);
        assert(request(R"({"op":"take"})"));
        tick();assert(p.phase==P::Ready && p.preview.size()==24);
        struct { BITMAPINFOHEADER header; uint8_t bytes[16]; } dib{};
        p.FillDib(&dib.header);
        assert(dib.header.biWidth==2 && dib.header.biHeight==2 && dib.header.biBitCount==32);
        const uint8_t expected[]={255,0,0,255, 255,255,255,255, 0,0,255,255, 0,255,0,255};
        assert(!memcmp(dib.bytes,expected,16));
        assert(request(R"({"op":"copy","id":99})"));
        assert(!request(R"({"op":"save","id":1})"));
        assert(request(R"({"op":"copy","id":1})"));
        p.worker.wait();p.FinishWrite();assert(p.phase==P::Saved && arms==1);
        ScreenshotManager::WicWriter::DecodedImage decoded;
        assert(ScreenshotManager::WicWriter::ReadImageForTest(p.saved,decoded));
        assert(decoded.width==2 && decoded.height==2 && !memcmp(decoded.rgbaTopDown.data(),pattern,16));
        assert(!ScreenshotManager::WicWriter::WritePngRgba(p.saved,2,2,pattern,false));
        busy=true;assert(!request(R"({"op":"take"})"));tick();assert(p.phase==P::Failed && arms==1);
        busy=false;assert(!request(R"({"op":"take"})"));tick();p.deadline=0;tick();
        assert(cancels==1 && p.phase==P::Failed);
        assert(!request(R"({"op":"take","clean":true})"));tick();assert(p.phase==P::Failed && arms==2);
        assert(!request(R"({"op":"take"})"));p.Tick(host,il,perf,"other",true);assert(p.phase==P::Failed && arms==2);
        puts("Present: PNG pixel round trip, single acquisition, collision, timeout, busy, no fallback, scene switch OK");
        memcpy(data+32,pattern+8,8);memcpy(data+40,pattern,8);
        il.ready=true;
        il.domainGet=[]()->void*{return &root;};
        il.domainGetAssemblies=[](void* o,size_t* count){static void* assembly=o;*count=1;return &assembly;};
        il.assemblyGetImage=il.objectUnbox=[](void* o){return o;};
        il.classFromName=[](void* o,const char*,const char*){return o;};
        il.classGetMethod=[](void*,const char* name,int)->void*{return const_cast<char*>(name);};
        il.arrayLength=[](void*)->uintptr_t{return 4;};
        il.gcTarget=il.objectUnbox;
        il.gcNew=[](void* o,bool){++pins;return o;};
        il.gcFree=[](void*){--pins;};
        il.runtimeInvoke=[](void* m,void* self,void** a,void** ex)->void*{
            std::string_view name(static_cast<char*>(m));
            if(name=="Request"){requestedTarget=a[0];return &tokens[requests++%8];}
            if(name=="Blit"){
                assert(a[0]==&rt && a[1]==&scaled && srgbWrite);
                active=&scaled;++blits;
                if(failBlit)*ex=&root;
                return nullptr;
            }
            if(name=="get_sRGBWrite")return &srgbWrite;
            if(name=="set_sRGBWrite"){srgbWrite=*static_cast<bool*>(a[0]);return nullptr;}
            if(name=="get_sRGB" || name=="Create"){static bool yes=true;return &yes;}
            if(self==&scaled && name==".ctor"){
                scaledW=*static_cast<unsigned*>(a[0]);scaledH=*static_cast<unsigned*>(a[1]);
                assert(*static_cast<int*>(a[2])==0);return nullptr;
            }
            if(self==&scaled && name=="get_width")return &scaledW;
            if(self==&scaled && name=="get_height")return &scaledH;
            if(name=="main")return &root;
            if(name=="done" && self==delayed){static bool no=false;return &no;}
            if(name=="get_targetTexture")return &rt;
            if(name=="failed")return &gpuError;
            if(name=="bytes"){static unsigned n;n=requestedTarget==&scaled?scaledW*scaledH*4:dim*(overrideHeight?overrideHeight:dim)*4;return &n;}
            if(name=="raw"){static const void* buf;buf=input?input:data+32;return &buf;}
            if(name=="done" || name=="IsCreated"){static bool yes=true;return &yes;}
            if(name=="get_active")return active;
            if(name=="set_active")active=a[0];
            else if(name=="get_height" || name=="get_width")return name=="get_height" && overrideHeight?&overrideHeight:&dim;
            else if(name=="GetPixels32")return data;
            else if(name=="ReadPixels"){++syncReads;assert(active==&rt);if(failRead)*ex=&root;}
            else if(name=="Destroy")++destroyed;
            else assert(name==".ctor");
            return nullptr;
        };
        auto alloc=[](void*)->void*{return &root;};
        assert(p.ReadClean(il,&rt,alloc) && !memcmp(p.pixels.data(),pattern,16));
        assert(active==&other && pins==0 && destroyed==1);
        failRead=true;assert(!p.ReadClean(il,&rt,alloc));
        assert(active==&other && pins==0 && destroyed==2);
        if(MovieColor::Supported(16,4)){
            alignas(64) uint8_t src[256],flipped[256],yuv[96];
            for(unsigned i=0;i<256;++i)src[i]=uint8_t(i*73+(i/5)*19);
            MovieReadback::CopyRows(flipped,src,64,4);
            for(int y=0;y<4;++y)assert(!memcmp(flipped+y*64,src+(3-y)*64,64));
            MovieColor::Pack(flipped,yuv,16,4);
            for(int y=0;y<4;++y)for(int x=0;x<16;++x){
                auto* rgb=flipped+4*(16*y+x);
                assert(yuv[y*16+x]==16+((4207*rgb[0]+8260*rgb[1]+1604*rgb[2]+8192)>>14));
                if((x|y)&1)continue;
                auto sum=[&](int c){return rgb[c]+rgb[c+4]+rgb[c+64]+rgb[c+68];};
                int r=sum(0),g=sum(1),b=sum(2),j=(y/2)*8+x/2;
                assert(yuv[64+j]==128+((-2428*r-4768*g+7196*b+32768)>>16));
                assert(yuv[80+j]==128+((7196*r-6026*g-1170*b+32768)>>16));
            }
            puts("Streaming copy direction and I420 channels match scalar reference");
        }
        MovieReadback rb;
        std::vector<uint8_t> pixels(16);
        int before=syncReads;
        rb.resolved=true;failRead=false;
        assert(!rb.Prepare(il) && !rb.Submit(il,&rt,2,2,1) && syncReads==before);
        rb.request=(void*)"Request";rb.done=(void*)"done";rb.failed=(void*)"failed";
        rb.bytes=(void*)"bytes";rb.raw=(void*)"raw";
        assert(!rb.Submit(il,&rt,4,2,5));
        delayed=&tokens[0];
        for(int i=0;i<3;++i)assert(rb.Submit(il,&rt,2,2,100+i));
        assert(rb.Full() && pins==3 && !rb.Submit(il,&rt,2,2,104));
        rb.Harvest(il,2,2,150);
        assert(pins==1 && rb.Pending()==3);
        const char* fault{};int64_t t{};
        assert(rb.Drain(il,pixels,t,fault)==0);
        memset(data+32,0,16);
        rb.Harvest(il,2,2,5000100);
        assert(!pins && rb.Drain(il,pixels,t,fault)<0 && std::string_view(fault)=="request_timeout");
        for(int i=1;i<3;++i)
            assert(rb.Drain(il,pixels,t,fault)==1 && t==100+i && !memcmp(pixels.data(),pattern,16));
        delayed=nullptr;
        for(int i=0;i<8;++i){
            gpuError=i<7;
            assert(rb.Submit(il,&rt,2,2,i));
            rb.Harvest(il,2,2,i+1);
            int state=rb.Drain(il,pixels,t,fault);
            assert(state==(gpuError?-1:1) && !pins && rb.Async() && syncReads==before);
        }
        assert(rb.Submit(il,&rt,2,2,106));
        rb.Release(il);assert(!pins && !rb.Async());
        assert(MovieReadback::CanScale(3840,2160,2560,1440));
        assert(!MovieReadback::CanScale(3840,2160,1920,1200));
        assert(!MovieReadback::CanScale(1280,720,2560,1440));
        assert(!MovieReadback::CanScale(2560,1440,2560,1440));
        dim=3840;overrideHeight=2160;
        rb.getActive=(void*)"get_active";rb.setActive=(void*)"set_active";
        rb.blit=(void*)"Blit";rb.destroy=(void*)"Destroy";
        auto setup=[&]{
            return rb.InitScale(il,&rt,3840,2160,2560,1440,&root,
                [](void*)->void*{return &scaled;},(void*)".ctor",(void*)"Create");
        };
        failBlit=true;
        assert(!setup() && !pins && !srgbWrite && active==&other);
        failBlit=false;
        assert(setup() && pins==1 && !srgbWrite && active==&other);
        rb.request=(void*)"Request";
        assert(rb.Submit(il,&rt,2560,1440,501) && requestedTarget==&scaled && pins==2);
        assert(active==&other && !srgbWrite);
        rb.Harvest(il,2560,1440,502);
        assert(rb.Drain(il,pixels,t,fault)==1 && pixels.size()==2560*1440*4 && t==501);
        failBlit=true;
        assert(!rb.Submit(il,&rt,2560,1440,502) && active==&other && !srgbWrite && pins==1);
        failBlit=false;
        dim=1280;
        assert(!rb.Submit(il,&rt,2560,1440,503) && blits==4);
        rb.Release(il);assert(!pins && !rb.scalePin && syncReads==before);
        overrideHeight=0;requestedTarget=nullptr;
        puts("4K to 1440 async target, dimensions, active target and sRGB restore, failure cleanup OK");
        puts("Async only: delayed head, early layer recycling, repeated errors, recovery and cancellation OK");
        if(_wgetenv(L"STAGE_MOVIE_CLEAN")){
            StageMovie movie;
            dim=128;il.mCameraMain=(void*)"main";
            memset(data+32,200,128*128*4);
            auto& reader=MovieTest::Reader(movie);
            reader.resolved=true;reader.request=(void*)"Request";reader.done=(void*)"done";
            reader.failed=(void*)"failed";reader.bytes=(void*)"bytes";reader.raw=(void*)"raw";
            GakuMotion::jsonlite::Value a;
            std::string error,out;
            assert(GakuMotion::jsonlite::ParseText(R"({"op":"start","clean":true,"size":"2160","fps":24,"audio":false})",a,error));
            assert(!movie.Command(&a,plugins.wstring(),"song",true,false,out));
            auto limit=MovieTime()+300000000;
            movie.SetRenderHook(true);
            while(movie.Busy() && MovieTime()<limit){
                movie.Tick(host,"song",true,&il,&perf);
                movie.AfterRender(il,perf,&root);
                if(MovieTest::Frames(movie)>=12 && dim==128)dim=64;
                Sleep(4);
            }
            assert(syncReads==before && out.size());
            GakuMotion::jsonlite::Value query;
            movie.Command(&query,L"","",false,false,out);
            assert(out.find("\"renderSubmits\":12")!=std::string::npos);
            movie.SetRenderHook(false);
            assert(dim==64 && !pins && arms==2 && !movie.Busy());
            assert(std::filesystem::file_size(MovieTest::Saved(movie))>0);
            dim=128;
            reader.resolved=true;reader.request=(void*)"Request";reader.done=(void*)"done";
            reader.failed=(void*)"failed";reader.bytes=(void*)"bytes";reader.raw=(void*)"raw";
            assert(GakuMotion::jsonlite::ParseText(R"({"op":"start","range":true,"inPoint":1,"outPoint":1.5,"clean":true,"size":"720","fps":24,"audio":false})",a,error));
            assert(!movie.Command(&a,plugins.wstring(),"song",true,false,out,2,0));
            limit=MovieTime()+300000000;
            bool entered=false,held=false;
            while(movie.Busy() && MovieTime()<limit){
                if(!entered){
                    GakuMotion::jsonlite::Value status;
                    assert(GakuMotion::jsonlite::ParseText(R"({"op":"status"})",status,error));
                    movie.Command(&status,plugins.wstring(),"song",true,false,out);
                    entered=out.find("waiting")!=std::string::npos;
                }
                if(!held && reader.Pending()){
                    movie.Observe(1.1f,false);movie.Tick(host,"song",true,&il,&perf);
                    Sleep(200);held=true;
                }
                movie.Observe(entered?(MovieTest::Frames(movie)>=11 && reader.Pending()?1.5f:1.2f):0.f,true);
                movie.Tick(host,"song",true,&il,&perf);
                Sleep(4);
            }
            movie.Command(&query,L"","",false,false,out);
            assert(syncReads==before);
            assert(entered && held && !pins && arms==2 && !movie.Busy());
            std::filesystem::copy_file(MovieTest::Saved(movie),plugins.parent_path()/"range-clean.mp4",std::filesystem::copy_options::overwrite_existing);
            dim=2560;overrideHeight=1440;
            reader.resolved=true;reader.request=(void*)"Request";reader.done=(void*)"done";
            reader.failed=(void*)"failed";reader.bytes=(void*)"bytes";reader.raw=(void*)"raw";
            auto bench=_wgetenv(L"STAGE_BENCH");
            if(bench){
                if(_wgetenv(L"STAGE_INPUT_1080")){dim=1920;overrideHeight=1080;}
                size_t bytes=size_t(dim)*overrideHeight*4;
                footage.resize(60*bytes);
                std::ifstream f(bench,std::ios::binary);
                assert(f.read(reinterpret_cast<char*>(footage.data()),footage.size()));
            }
            movie.SetRenderHook(!bench);
            int64_t start{},sum{},peak{},ticks{};
            assert(GakuMotion::jsonlite::ParseText(R"({"op":"start","clean":true,"size":"1440","encoder":"hevc_nvenc","fps":120,"audio":false})",a,error));
            assert(!movie.Command(&a,plugins.wstring(),"song",true,false,out));
            limit=MovieTime()+300000000;
            auto base=requests;
            bool stopped=false;
            while(movie.Busy() && MovieTime()<limit){
                auto n=requests-base;
                gpuError=!bench && n>=20 && n<27;
                const auto t=MovieTime();
                if(bench){
                    if(n && !start)start=t;
                    input=footage.data()+(start?(t-start)/333333%60:0)*dim*overrideHeight*4;
                }
                movie.Tick(host,"song",true,&il,&perf);
                memset(data+32,n%256,4096);
                if(!bench)movie.AfterRender(il,perf,&root);
                if(start && !stopped){
                    auto cost=MovieTime()-t;sum+=cost;++ticks;peak=std::max(peak,cost);
                }
                if((bench?(start && t-start>=60000000):n>=360) && !stopped){
                    assert(GakuMotion::jsonlite::ParseText(R"({"op":"stop"})",a,error));
                    assert(!movie.Command(&a,L"","",false,false,out));
                    stopped=true;
                }
                if(bench)while(MovieTime()-t<82000)SwitchToThread();
                else Sleep(1);
            }
            if(bench)fprintf(stderr,"ticks=%lld avg=%.3fms peak=%.3fms\n",ticks,sum/1e4/ticks,peak/1e4);
            movie.Command(&query,L"","",false,false,out);
            fprintf(stderr,"1440p120 %s\n",out.c_str());
            fprintf(stderr,"submitted=%d stopped=%d pins=%d\n",requests-base,stopped,pins);
            assert(stopped && !movie.Busy() && syncReads==before && !pins);
            if(!bench)assert(out.find("\"readbackFailures\":7,")!=std::string::npos);
            assert(std::filesystem::file_size(MovieTest::Saved(movie))>0);
            puts("Clean range: automatic start, paused readback, final request drain, no Present OK");
            puts("Clean movie: mock camera to real 4K file, resolution change stopped capture without Present OK");
        }
        puts("Clean: texture orientation, active target restore on success/exception, release OK");
    }
};
}
int main(){GakuStage::PhotoTest::Run();}

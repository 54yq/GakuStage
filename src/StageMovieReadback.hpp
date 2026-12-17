#pragma once
#include <immintrin.h>
namespace GakuStage {
// Only invoked on the Unity thread. Never force a render or wait for a GPU request.
class MovieReadback {
    friend struct PhotoTest;
    struct Item { void* pin{};int64_t stamp{}; std::vector<uint8_t> pixels; const char* error{}; };
    std::array<Item,3> items{};
    size_t head{}, count{};
    void *request{},*done{},*failed{},*bytes{},*raw{};
    bool resolved{};

    // Stream whole rows without evicting the live scene from the CPU caches.
    // Mapped write-combined GPU pages need streaming loads as well.
    __declspec(noinline) static void CopyRows(uint8_t* dst,const uint8_t* src,size_t pitch,unsigned h){
        for(unsigned y=0;y<h;++y){
            auto* row=dst+(h-1-y)*pitch;
            const auto* from=src+y*pitch;
            for(size_t x=0;x<pitch;x+=64){
                auto* a=reinterpret_cast<__m128i*>(const_cast<uint8_t*>(from+x));
                auto* b=reinterpret_cast<__m128i*>(row+x);
                const auto p=_mm_stream_load_si128(a),q=_mm_stream_load_si128(a+1);
                const auto r=_mm_stream_load_si128(a+2),t=_mm_stream_load_si128(a+3);
                _mm_stream_si128(b,p);_mm_stream_si128(b+1,q);
                _mm_stream_si128(b+2,r);_mm_stream_si128(b+3,t);
            }
        }
        _mm_sfence();
    }
    static void* Method(UnityIl2CppBridge& il,void* klass,const char* name,
                        const char* result,std::initializer_list<const char*> args) {
        auto module=GetModuleHandleW(L"GameAssembly.dll");
        auto returns=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_method_get_return_type"));
        auto release=reinterpret_cast<void(*)(void*)>(GetProcAddress(module,"il2cpp_free"));
        if(!klass || !returns || !release || !il.classGetMethods || !il.methodGetName ||
           !il.methodGetParamCount || !il.typeGetName || !il.methodGetParam)return nullptr;
        auto match=[&](void* type,const char* wanted){
            auto* text=type ? il.typeGetName(type) : nullptr;
            bool ok=text && std::string_view(text)==wanted;
            if(text)release(text);return ok;
        };
        void* iter{};
        while(auto* m=il.classGetMethods(klass,&iter)){
            auto* n=il.methodGetName(m);
            if(!n || strcmp(n,name) || il.methodGetParamCount(m)!=args.size() || !match(returns(m),result))continue;
            unsigned i=0;bool good=true;
            for(auto* arg:args) if(!match(il.methodGetParam(m,i++),arg)){good=false;break;}
            if(good)return m;
        }
        return nullptr;
    }
    void Resolve(UnityIl2CppBridge& il) {
        resolved=true;
        auto* api=il.FindClass("UnityEngine.Rendering","AsyncGPUReadback");
        auto* type=il.FindClass("UnityEngine.Rendering","AsyncGPUReadbackRequest");
        auto* sys=il.FindClass("UnityEngine","SystemInfo");
        if(!api || !type || !sys || !il.ReadBool(il.classGetMethod(sys,"get_supportsAsyncGPUReadback",0),nullptr))return;
        done=il.classGetMethod(type,"get_done",0);
        failed=il.classGetMethod(type,"get_hasError",0);
        bytes=il.classGetMethod(type,"get_layerDataSize",0);
        raw=Method(il,type,"GetDataRaw","System.IntPtr",{"System.Int32"});
        if(!done || !failed || !bytes || !raw)return;
        request=Method(il,api,"Request","UnityEngine.Rendering.AsyncGPUReadbackRequest",
            {"UnityEngine.Texture","System.Int32","UnityEngine.TextureFormat","System.Action<UnityEngine.Rendering.AsyncGPUReadbackRequest>"});
    }
    // A regular RenderTexture owned by the recording (never a camera target
    // or a temporary from the engine pool). Blit and Request share GPU order.
    void *scalePin{},*blit{},*getActive{},*setActive{},*destroy{};
    void *getSrgb{},*setSrgb{};
    bool writeSrgb{};
    unsigned sourceW{},sourceH{};
    void ReleaseScale(UnityIl2CppBridge& il){
        if(scalePin){
            if(auto* target=il.gcTarget(scalePin)){
                void* args[]{target};
                il.Invoke(destroy,nullptr,args);
            }
            il.gcFree(scalePin);
        }
        scalePin=nullptr;sourceW=sourceH=0;
        getSrgb=setSrgb=nullptr;
    }
    void* Scale(UnityIl2CppBridge& il,void* source){
        auto* target=il.gcTarget(scalePin);
        if(!target || source==target)return nullptr;
        void* ex{};
        auto* previous=il.runtimeInvoke(getActive,nullptr,nullptr,&ex);
        if(ex || previous==target)return nullptr;
        bool oldSrgb=false,changed=false;
        if(getSrgb && setSrgb){
            auto* boxed=il.runtimeInvoke(getSrgb,nullptr,nullptr,&ex);
            auto* value=boxed && !ex?il.objectUnbox(boxed):nullptr;
            if(!value)return nullptr;
            oldSrgb=*static_cast<bool*>(value);
            if(oldSrgb!=writeSrgb){
                void* args[]{&writeSrgb};
                il.runtimeInvoke(setSrgb,nullptr,args,&ex);
                if(ex)return nullptr;
                changed=true;
            }
        }
        void* args[]{source,target};
        il.runtimeInvoke(blit,nullptr,args,&ex);
        void* restore[]{previous};
        void* restoreError{};
        il.runtimeInvoke(setActive,nullptr,restore,&restoreError);
        void* colorError{};
        if(changed){
            void* reset[]{&oldSrgb};
            il.runtimeInvoke(setSrgb,nullptr,reset,&colorError);
        }
        return ex || restoreError || colorError ? nullptr : target;
    }
public:
    static bool CanScale(unsigned w,unsigned h,unsigned outW,unsigned outH){
        return outW && outH && outW<w && outH<h && uint64_t(w)*outH==uint64_t(h)*outW;
    }
    bool PrepareScale(UnityIl2CppBridge& il,void* source,unsigned w,unsigned h,unsigned outW,unsigned outH){
        if((!CanScale(w,h,outW,outH) && (w!=outW || h!=outH)) || !il.OnRuntimeThread() || !il.runtimeInvoke || scalePin)return false;
        auto* type=il.FindClass("UnityEngine","RenderTexture");
        auto* graphics=il.FindClass("UnityEngine","Graphics");
        auto* object=il.FindClass("UnityEngine","Object");
        if(!type || !graphics || !object)return false;
        auto alloc=reinterpret_cast<StagePhoto::Allocate>(GetProcAddress(GetModuleHandleW(L"GameAssembly.dll"),"il2cpp_object_new"));
        auto* ctor=Method(il,type,".ctor","System.Void",{"System.Int32","System.Int32","System.Int32"});
        auto* create=il.classGetMethod(type,"Create",0);
        blit=Method(il,graphics,"Blit","System.Void",{"UnityEngine.Texture","UnityEngine.RenderTexture"});
        destroy=il.classGetMethod(object,"Destroy",1);
        getActive=il.classGetMethod(type,"get_active",0);
        setActive=il.classGetMethod(type,"set_active",1);
        if(!alloc || !ctor || !create || !blit || !destroy || !getActive || !setActive)return false;
        return InitScale(il,source,w,h,outW,outH,type,alloc,ctor,create);
    }
private:
    bool InitScale(UnityIl2CppBridge& il,void* source,unsigned w,unsigned h,unsigned outW,unsigned outH,
                   void* type,StagePhoto::Allocate alloc,void* ctor,void* create){
        auto* target=alloc(type);
        if(!target || !(scalePin=il.gcNew(target,false)))return false;
        int depth=0;void* args[]{&outW,&outH,&depth};void* ex{};
        il.runtimeInvoke(ctor,target,args,&ex);
        if(ex){il.gcFree(scalePin);scalePin=nullptr;return false;}
        unsigned x{},y{};
        if(!il.ReadBool(create,target) || !Dimensions(il,target,x,y) || x!=outW || y!=outH){
            ReleaseScale(il);return false;
        }
        auto* gl=il.FindClass("UnityEngine","GL");
        auto* srgb=il.classGetMethod(type,"get_sRGB",0);
        if(gl && srgb){
            getSrgb=il.classGetMethod(gl,"get_sRGBWrite",0);
            setSrgb=il.classGetMethod(gl,"set_sRGBWrite",1);
            writeSrgb=il.ReadBool(srgb,target);
        }
        if(!Scale(il,source)){ReleaseScale(il);return false;}
        sourceW=w;sourceH=h;
        return true;
    }
private:
    void Pop(UnityIl2CppBridge& il){
        auto& item=items[head];
        if(item.pin)il.gcFree(item.pin);
        item.pin=nullptr;item.error=nullptr;item.stamp=0;
        head=(head+1)%items.size();--count;
    }
public:
    using Buffers=std::array<std::vector<uint8_t>,3>;
    void Seed(Buffers& buffers){
        for(size_t i=0;i<items.size();++i)items[i].pixels.swap(buffers[i]);
    }
    void* OutputTexture(UnityIl2CppBridge& il){
        return scalePin?il.gcTarget(scalePin):nullptr;
    }
    void* UpdateOutput(UnityIl2CppBridge& il,void* source){
        unsigned x{},y{};
        return scalePin && Dimensions(il,source,x,y) && x==sourceW && y==sourceH?Scale(il,source):nullptr;
    }
    bool Prepare(UnityIl2CppBridge& il){
        if(!resolved)Resolve(il);
        return Async();
    }
    bool Async()const{return request!=nullptr;}
    size_t Pending()const{return count;}
    bool Full()const{return count==items.size();}
    void Release(UnityIl2CppBridge& il) {
        while(count)Pop(il);
        ReleaseScale(il);
        for(auto& item:items)item={};
        head=0;request=nullptr;resolved=false;
    }
    static bool Dimensions(UnityIl2CppBridge& il,void* rt,unsigned& w,unsigned& h){
        if(!rt || !il.ready || !il.OnRuntimeThread())return false;
        auto* type=il.FindClass("UnityEngine","RenderTexture");
        if(!type || !il.ReadBool(il.classGetMethod(type,"IsCreated",0),rt))return false;
        w=il.ReadValue<unsigned>(il.classGetMethod(type,"get_width",0),rt);
        h=il.ReadValue<unsigned>(il.classGetMethod(type,"get_height",0),rt);
        return w && h;
    }
    // A completed Unity layer is short-lived. Harvest every slot even when the
    // oldest request is pending or the encoder is busy. Only Drain is ordered.
    void Harvest(UnityIl2CppBridge& il,unsigned w,unsigned h,int64_t now){
        for(size_t i=0;i<count;++i){
            auto& item=items[(head+i)%items.size()];
            if(!item.pin)continue;
            auto* boxed=il.gcTarget(item.pin);
            auto* self=boxed?il.objectUnbox(boxed):nullptr;
            if(!self)item.error="request_lost";
            else if(!il.ReadValue<bool>(done,self,false)){
                if(now-item.stamp<5000000)continue;
                item.error="request_timeout";
            }else if(il.ReadValue<bool>(failed,self,true))item.error="gpu_error";
            else if(il.ReadValue<unsigned>(bytes,self,0)!=size_t(w)*h*4)item.error="layer_size";
            else{
                int zero=0;void* args[]{&zero};
                auto* pixels=il.ReadValue<const uint8_t*>(raw,self,nullptr,args);
                if(!pixels)item.error="layer_missing";
                else{
                    const size_t pitch=size_t(w)*4;
                    if(pitch%64==0 && ((uintptr_t(pixels)|uintptr_t(item.pixels.data()))&15)==0 &&
                       IsProcessorFeaturePresent(PF_SSE4_1_INSTRUCTIONS_AVAILABLE))
                        CopyRows(item.pixels.data(),pixels,pitch,h);
                    else for(unsigned y=0;y<h;++y)
                        memcpy(item.pixels.data()+y*pitch,pixels+(h-1-y)*pitch,pitch);
                }
            }
            il.gcFree(item.pin);item.pin=nullptr;
        }
    }
    int Drain(UnityIl2CppBridge& il,std::vector<uint8_t>& rgba,int64_t& stamp,const char*& error){
        if(!count || items[head].pin)return 0;
        auto& item=items[head];
        stamp=item.stamp;error=item.error;
        if(!error)rgba.swap(item.pixels);
        Pop(il);
        return error?-1:1;
    }
    bool Submit(UnityIl2CppBridge& il,void* rt,unsigned w,unsigned h,int64_t stamp){
        unsigned x{},y{};
        if(!request || Full() || !Dimensions(il,rt,x,y))return false;
        if(scalePin){
            if(x!=sourceW || y!=sourceH)return false;
            rt=Scale(il,rt);
            if(!rt)return false;
        }else if(x!=w || y!=h)return false;
        auto& item=items[(head+count)%items.size()];
        item.pixels.resize(size_t(w)*h*4);
        int mip=0,rgba32=4;
        void* args[]{rt,&mip,&rgba32,nullptr};
        auto* result=il.Invoke(request,nullptr,args);
        item.pin=result?il.gcNew(result,false):nullptr;
        if(!item.pin)return false;
        item.stamp=stamp;++count;
        return true;
    }
};
}

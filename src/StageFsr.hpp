#pragma once
namespace GakuStage {
struct StageFsr {
    int preset=0, sharp=30, ssaa=0;
    float SampleScale()const{return ssaa==2?2.f:ssaa==1?1.5f:1.f;}
    int Key(bool live,bool offline)const{
        if(!preset&&!ssaa)return 0;
        if(!live)return -3;
        if(ssaa)return 1000+ssaa;
        return offline?-2:preset*101+sharp;
    }
    bool Read(const GakuMotion::jsonlite::Value& v){
        int p=v.IntPath("fsr",preset),s=v.IntPath("fsrSharp",sharp);
        int a=v.IntPath("ssaa",ssaa);
        if(p<0||p>4||s<0||s>100||a<0||a>2)return false;
        if(p&&a){
            if(v.Find("ssaa")&&v.Find("fsr"))return false;
            if(v.Find("ssaa"))p=0;else a=0;
        }
        preset=p;sharp=s;ssaa=a;return true;
    }
    std::string Fields()const{
        return R"(,"ssaa":)"+std::to_string(ssaa)+R"(,"fsr":)"+std::to_string(preset)+R"(,"fsrSharp":)"+std::to_string(sharp);
    }
    struct Runtime {
        template<class T> struct Property {
            void *get{},*set{};
            T before{},written{};
            bool owned{};
            template<class IL> bool Bind(IL& il,void* type,void* obj,const char* name,T invalid){
                get=il.classGetMethod(type,("get_"+std::string(name)).c_str(),0);
                set=il.classGetMethod(type,("set_"+std::string(name)).c_str(),1);
                if(!get||!set)return false;
                before=il.template ReadValue<T>(get,obj,invalid);
                return before!=invalid;
            }
            template<class IL> bool Matches(IL& il,void* obj){
                return il.template ReadValue<T>(get,obj,T(255))==written;
            }
            template<class IL> bool Apply(IL& il,void* obj,T value){
                written=value;
                void* args[]{&written};
                if(before!=value){
                    owned=true;
                    if(!il.InvokeSetter(set,obj,args))return false;
                }
                return Matches(il,obj);
            }
            template<class IL> bool Restore(IL& il,void* obj){
                if(!owned)return true;
                if(!obj)return false;
                auto current=il.template ReadValue<T>(get,obj,T(255));
                if(current==T(255))return false;
                if(current==written){
                    void* args[]{&before};
                    if(!il.InvokeSetter(set,obj,args)||il.template ReadValue<T>(get,obj,T(255))!=before)return false;
                }
                owned=false;return true;
            }
        };
        Property<int> filter;
        Property<float> scale,sharpness;
        Property<unsigned char> custom;
        void* pin{};
        int key=-1;
        uint64_t check{};
        const char* status="off";
        template<class IL> bool Release(IL& il){
            if(!pin)return true;
            auto* obj=il.gcTarget(pin);
            bool ok=scale.Restore(il,obj);
            ok=filter.Restore(il,obj)&&ok;
            ok=sharpness.Restore(il,obj)&&ok;
            ok=custom.Restore(il,obj)&&ok;
            if(!ok){status="restore";return false;}
            il.gcFree(pin);pin=nullptr;return true;
        }
        bool SampleReady(const StageFsr& cfg)const{
            return pin&&key==1000+cfg.ssaa&&cfg.ssaa&&scale.written==cfg.SampleScale()&&std::string_view(status)=="readback";
        }
        template<class IL> bool ApplySamples(IL& il,void* type,void* obj,float ratio){
            if(!scale.Bind(il,type,obj,"renderScale",-1.f)||!(scale.before>0&&scale.before<=2)||
               !filter.Bind(il,type,obj,"upscalingFilter",-1))return false;
            pin=il.gcNew(obj,false);
            if(!pin)return false;
            // Automatic filter lets URP downsample without enabling FSR sharpening.
            if(filter.Apply(il,obj,0)&&scale.Apply(il,obj,ratio))return true;
            Release(il);return false;
        }
        template<class IL> bool Apply(IL& il,void* type,void* obj,const StageFsr& cfg,int fsr){
            static constexpr float ratios[]{1,5.f/6,2.f/3,1/1.7f,.5f};
            if(!filter.Bind(il,type,obj,"upscalingFilter",-1)||!scale.Bind(il,type,obj,"renderScale",-1.f)||
               !sharpness.Bind(il,type,obj,"fsrSharpness",-1.f)||!custom.Bind(il,type,obj,"fsrOverrideSharpness",255)||
               !(scale.before>0&&scale.before<=2)||!(sharpness.before>=0&&sharpness.before<=1)||custom.before>1)return false;
            pin=il.gcNew(obj,false);
            if(!pin)return false;
            if(filter.Apply(il,obj,fsr)&&custom.Apply(il,obj,1)&&sharpness.Apply(il,obj,cfg.sharp/100.f)&&
               scale.Apply(il,obj,ratios[cfg.preset]))return true;
            Release(il);return false;
        }
        void Update(UnityIl2CppBridge& il,const StageFsr& cfg,bool live,bool offline,uint64_t now){
            int next=cfg.Key(live,offline);
            if(key==next&&(!pin||now<check))return;
            if(key!=next){
                if(!Release(il))return;
                key=next;
                status=!next?"off":next==-2?"offline":next==-3?"waiting":"unsupported";
                if(next<=0)return;
            }
            check=now+500;
            auto* graphics=il.FindClass("UnityEngine.Rendering","GraphicsSettings");
            auto* type=il.FindClass("UnityEngine.Rendering.Universal","UniversalRenderPipelineAsset");
            auto* obj=graphics?il.Invoke(il.classGetMethod(graphics,"get_currentRenderPipeline",0),nullptr):nullptr;
            if(pin){
                if(obj&&obj==il.gcTarget(pin)&&scale.Matches(il,obj)&&filter.Matches(il,obj)&&
                   (cfg.ssaa||(custom.Matches(il,obj)&&sharpness.Matches(il,obj))))return;
                status="conflict";Release(il);return;
            }
            auto module=GetModuleHandleW(L"GameAssembly.dll");
            if(!module||!obj||!type)return;
            auto klass=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_object_get_class"));
            if(!klass||klass(obj)!=type)return;
            if(cfg.ssaa){
                if(ApplySamples(il,type,obj,cfg.SampleScale()))status="readback";
                return;
            }
            auto field=reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(module,"il2cpp_class_get_field_from_name"));
            auto read=reinterpret_cast<void(*)(void*,void*)>(GetProcAddress(module,"il2cpp_field_static_get_value"));
            auto* options=il.FindClass("UnityEngine.Rendering.Universal","UpscalingFilterSelection");
            if(!field||!read||!options)return;
            auto* item=field(options,"FSR");
            if(!item)return;
            int fsr=-1;
            read(item,&fsr);
            if(fsr>0&&fsr<16&&Apply(il,type,obj,cfg,fsr))status="readback";
        }
    };
};
}

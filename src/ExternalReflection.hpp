#pragma once
#include "PhotographyLighting.hpp"

namespace GakuStage::external {
// Add a transparent, depth-equal pass. Never replace the scene's base material.
struct ReflectionLayers {
    using IL=UnityIl2CppBridge;
    struct Settings {
        int mode{},gain=85,rough=32,yaw{},tile=100,rgb=0xffffff,source=-1;
    };
    struct Target {
        std::string name;
        void *renderer{},*original{},*texture{},*layer{};
        bool floor{},dirty{};
        Settings value;
    };
    std::vector<Target> targets;
    void *material{},*getMaterials{},*setMaterials{},*copy{},*destroy{},*setFloat{},*setColor{},*setTexture{};
    void *bundle{},*prototype{},*timeline{};
    using Write=void(*)(void*,void**,void*);
    Write write{};
    std::string error;
    int skipped{};
    static void Free(IL& il,void*& handle){if(handle)il.gcFree(std::exchange(handle,nullptr));}
    static void** Items(void* array){return reinterpret_cast<void**>(static_cast<char*>(array)+32);}
    void Bind(IL& il,int scene,bool meni){
        if(!targets.empty())Clear(il);
        auto* mesh=il.FindClass("UnityEngine","MeshRenderer");
        auto* object=il.FindClass("UnityEngine","Object");
        material=il.FindClass("UnityEngine","Material");
        auto mod=GetModuleHandleW(L"GameAssembly.dll");
        write=mod?reinterpret_cast<Write>(GetProcAddress(mod,"il2cpp_gc_wbarrier_set_field")):nullptr;
        if(!mesh || !object || !material || !write || !il.arrayNew || !il.cByte || !il.cAssetBundle)return;
        getMaterials=il.classGetMethod(il.cRenderer,"get_sharedMaterials",0);
        setMaterials=il.classGetMethod(il.cRenderer,"set_sharedMaterials",1);
        copy=il.FindMethodWithParams(object,"Instantiate",1,"UnityEngine.Object");
        destroy=il.FindMethodWithParams(object,"Destroy",1,"UnityEngine.Object");
        setFloat=il.FindMethodWithParams(material,"SetFloat",2,"String","Single");
        setColor=il.FindMethodWithParams(material,"SetColor",2,"String","Color");
        setTexture=il.FindMethodWithParams(material,"SetTexture",2,"String","Texture");
        auto* queue=il.classGetMethod(material,"get_renderQueue",0);
        auto* texture=il.classGetMethod(material,"get_mainTexture",0);
        auto* has=il.FindMethodWithParams(material,"HasProperty",1,"String");
        auto* get=il.FindMethodWithParams(material,"GetTexture",1,"String");
        if(!getMaterials||!setMaterials||!copy||!destroy||!setFloat||!setColor||!setTexture||!queue)return;
        auto name=[&](void* o){return MotionPathToUtf8(LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,o)));};
        PhotographyLighting::VisitSceneComponents(il,mesh,scene,[&](void* r,void* go){
            auto* arr=il.Invoke(getMaterials,r);
            if(!arr)return;
            auto* pin=il.gcNew(arr,true);
            if(!pin)return;
            auto* mat=il.arrayLength(arr)==1?Items(arr)[0]:nullptr;
            if(meni && mat && !timeline){
                void* key[]{il.stringNew("_StageLightTimeline")};
                if(il.ReadValue<bool>(has,mat,false,key))if(auto* tex=il.Invoke(get,mat,key))timeline=il.gcNew(tex,false);
            }
            if(mat && il.ReadValue<int>(queue,mat,3000)<=2500 && targets.size()<512){
                auto node=name(go);
                Target t;
                t.name=node+" / "+name(mat);
                t.floor=meni && node.starts_with("MeniNativeGround_");
                t.renderer=il.gcNew(r,false);
                t.original=pin;
                if(auto* tex=il.Invoke(texture,mat))t.texture=il.gcNew(tex,false);
                targets.push_back(std::move(t));
            }else{++skipped;il.gcFree(pin);}
        });
        std::stable_sort(targets.begin(),targets.end(),[](auto& a,auto& b){
            return a.floor!=b.floor?a.floor>b.floor:a.name<b.name;
        });
    }
    bool Load(IL& il){
        if(prototype)return true;
        static constexpr unsigned char bytes[]={
#include "ExternalReflection.inl"
        };
        if(!bundle){
            auto* load=il.FindMethodWithParams(il.cAssetBundle,"LoadFromMemory",1,"Byte[]");
            auto* arr=il.arrayNew(il.cByte,sizeof(bytes));
            auto* pin=arr?il.gcNew(arr,true):nullptr;
            if(!pin)return false;
            std::memcpy(static_cast<char*>(arr)+32,bytes,sizeof(bytes));
            void* args[]{arr};
            if(auto* b=il.Invoke(load,nullptr,args))bundle=il.gcNew(b,false);
            il.gcFree(pin);
        }
        if(!bundle)return false;
        auto* load=il.FindMethodWithParams(il.cAssetBundle,"LoadAsset",2,"String","System.Type");
        void* args[]{il.stringNew("reflection.mat"),il.typeGetObject(il.classGetType(material))};
        auto* mat=il.Invoke(load,il.gcTarget(bundle),args);
        auto* shader=il.FindClass("UnityEngine","Shader");
        auto* active=mat?il.Invoke(il.classGetMethod(material,"get_shader",0),mat):nullptr;
        if(!active||!shader||!il.ReadBool(il.classGetMethod(shader,"get_isSupported",0),active))return false;
        prototype=il.gcNew(mat,false);
        return prototype!=nullptr;
    }
    bool Apply(IL& il,Target& t){
        auto* r=il.gcTarget(t.renderer);
        auto& s=t.value;
        if(!s.mode){
            if(!t.layer)return true;
            void* args[]{il.gcTarget(t.original)};
            if(!il.InvokeSetter(setMaterials,r,args))return false;
            void* del[]{il.gcTarget(t.layer)};
            il.Invoke(destroy,nullptr,del);
            Free(il,t.layer);
            return true;
        }
        if(!Load(il))return false;
        const bool attach=!t.layer;
        if(attach){
            void* args[]{il.gcTarget(prototype)};
            auto* mat=il.Invoke(copy,nullptr,args);
            if(!mat || !(t.layer=il.gcNew(mat,false)))return false;
        }
        auto* mat=il.gcTarget(t.layer);
        auto number=[&](const char* key,float n){
            void* args[]{il.stringNew(key),&n};
            return il.InvokeSetter(setFloat,mat,args);
        };
        float rgba[]{((s.rgb>>16)&255)/255.f,((s.rgb>>8)&255)/255.f,(s.rgb&255)/255.f,s.gain*.01f};
        void* color[]{il.stringNew("_StageGrade"),rgba};
        bool ok=il.InvokeSetter(setColor,mat,color)&&number("_StageSkip",float(s.mode-1))&&
            number("_StageGround",s.rough*.01f)&&number("_Cutoff",s.yaw*.017453293f)&&number("_StageAmbientRow",s.tile*.01f);
        if(s.mode>1){
            void* args[]{il.stringNew(s.mode==2?"_StageAmbientTimeline":"_MainTex"),
                il.gcTarget(s.mode==2?timeline:targets[s.source].texture)};
            ok=ok&&il.InvokeSetter(setTexture,mat,args);
        }
        if(attach && ok){
            auto* arr=il.arrayNew(material,2);
            auto* pin=arr?il.gcNew(arr,true):nullptr;
            if(!pin)return false;
            write(arr,Items(arr),Items(il.gcTarget(t.original))[0]);
            write(arr,Items(arr)+1,mat);
            void* args[]{arr};
            ok=il.InvokeSetter(setMaterials,r,args);
            auto* check=ok?il.Invoke(getMaterials,r):nullptr;
            ok=check && il.arrayLength(check)==2 && Items(check)[1]==mat;
            il.gcFree(pin);
        }
        return ok;
    }
    void Tick(IL& il){
        for(auto& t:targets)if(std::exchange(t.dirty,false) && !Apply(il,t)){
            error="反光层加载或写入失败，请检查图形接口和目标网格。";
            t.value.mode=0;
            Apply(il,t);
        }
    }
    void Clear(IL& il){
        for(auto& t:targets){
            t.value.mode=0;
            Apply(il,t);
            Free(il,t.layer);Free(il,t.original);Free(il,t.renderer);Free(il,t.texture);
        }
        Free(il,timeline);Free(il,prototype);
        if(bundle){
            bool unload=true;void* args[]{&unload};
            il.Invoke(il.mUnloadBundle,il.gcTarget(bundle),args);
            Free(il,bundle);
        }
        targets.clear();skipped=0;error.clear();
    }
    bool Edit(const GakuMotion::jsonlite::Value& data){
        if(data.BoolPath("reset",false)){
            for(auto& t:targets){t.value={};t.dirty=true;}
            error.clear();
            return true;
        }
        int i=data.IntPath("index",-1);
        if(size_t(i)>=targets.size() || data.StringPath("name","")!=targets[i].name)return false;
        Settings s;
        s.mode=data.IntPath("mode",-1);
        s.source=data.IntPath("source",-1);
        if(s.mode<0||s.mode>3||(s.mode==2 && (!timeline||!targets[i].floor))||
            (s.mode==3 && (size_t(s.source)>=targets.size() || !targets[s.source].texture)))return false;
        s.gain=std::clamp(data.IntPath("gain",85),0,200);
        s.rough=std::clamp(data.IntPath("rough",32),0,100);
        s.tile=std::clamp(data.IntPath("tile",100),25,400);
        s.yaw=std::clamp(data.IntPath("yaw",0),-180,180);
        s.rgb=std::clamp(data.IntPath("rgb",0xffffff),0,0xffffff);
        for(auto& t:targets)if(&t==&targets[i] || (data.BoolPath("floors",false)&&targets[i].floor&&t.floor)){
            t.value=s;t.dirty=true;
        }
        error.clear();
        return true;
    }
    std::string Json() const {
        auto q=ExternalPackages::JsonString;
        auto n=[](int i){return std::to_string(i);};
        std::string items;
        for(auto& t:targets){
            auto& s=t.value;
            if(!items.empty())items+=',';
            items+=R"({"name":)"+q(t.name)+R"(,"floor":)"+n(t.floor)+R"(,"lamps":)"+n(t.floor&&timeline)+
                R"(,"texture":)"+n(t.texture!=nullptr)+R"(,"mode":)"+n(s.mode)+R"(,"source":)"+n(s.source)+
                R"(,"gain":)"+n(s.gain)+R"(,"rough":)"+n(s.rough)+R"(,"yaw":)"+n(s.yaw)+
                R"(,"tile":)"+n(s.tile)+R"(,"rgb":)"+n(s.rgb)+R"(,"pending":)"+n(t.dirty)+
                R"(,"attached":)"+n(t.layer!=nullptr)+"}";
        }
        return R"({"error":)"+q(error)+R"(,"skipped":)"+n(skipped)+R"(,"targets":[)"+items+"]}";
    }
};
}


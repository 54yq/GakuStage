#pragma once
#include "PhotographyLighting.hpp"

namespace GakuStage::external {
// Single-submesh surfaces use depth-equal passes, including when two parts
// share one base material. Never append a pass to a multi-submesh renderer:
// Unity would draw it on the last submesh, regardless of the selected slot.
struct ReflectionLayers {
    using IL=UnityIl2CppBridge;
    struct Settings {
        int mode{},gain=85,rough=32,yaw{},tile=100,rgb=0xffffff,source=-1;
        int base=0xffffff,brightness=100,receive=100;
        bool Tinted() const {return base!=0xffffff || brightness!=100;}
    };
    struct Target {
        std::string name,key;
        void *renderer{},*original{},*texture{},*layer{},*tint{};
        const char* colorProperty{};
        size_t slot{};
        bool floor{},dirty{},overlay=true,nativeFloor{};
        Settings value;
        bool Receives() const {return floor && !nativeFloor && value.receive>0;}
        bool NeedsPass() const {return value.mode || Receives();}
    };
    std::vector<Target> targets;
    void *material{},*getMaterials{},*setMaterials{},*copy{},*destroy{},*setFloat{},*setColor{},*setTexture{},*getColor{};
    void *bundle{},*prototype{},*tintPrototype{},*timeline{};
    using Write=void(*)(void*,void**,void*);
    Write write{};
    std::string error;
    int skipped{},lastGrade=-1,lastStrength=-1;
    bool needsShadows{};
    static void Free(IL& il,void*& handle){if(handle)il.gcFree(std::exchange(handle,nullptr));}
    static void** Items(void* array){return reinterpret_cast<void**>(static_cast<char*>(array)+32);}
    static bool Surface(int queue, float skip) {
        return queue>1000 && queue<=2500 && skip<.5f;
    }
    void Bind(IL& il,int scene,bool meni){
        Clear(il);
        auto* mesh=il.FindClass("UnityEngine","MeshRenderer");
        auto* object=il.FindClass("UnityEngine","Object");
        auto* goClass=il.FindClass("UnityEngine","GameObject");
        auto* tr=il.FindClass("UnityEngine","Transform");
        auto* filter=il.FindClass("UnityEngine","MeshFilter");
        auto* meshClass=il.FindClass("UnityEngine","Mesh");
        material=il.FindClass("UnityEngine","Material");
        auto mod=GetModuleHandleW(L"GameAssembly.dll");
        write=mod?reinterpret_cast<Write>(GetProcAddress(mod,"il2cpp_gc_wbarrier_set_field")):nullptr;
        if(!mesh || !object || !material || !write || !il.arrayNew || !il.cByte || !il.cAssetBundle ||
           !goClass || !tr || !filter || !meshClass || !il.cRenderer)return;
        auto* transform=il.classGetMethod(goClass,"get_transform",0);
        auto* parent=il.classGetMethod(tr,"get_parent",0);
        auto* ordinal=il.classGetMethod(tr,"GetSiblingIndex",0);
        auto* component=il.FindMethodWithParams(goClass,"GetComponent",1,"System.Type");
        auto* sharedMesh=il.classGetMethod(filter,"get_sharedMesh",0);
        auto* subMeshes=il.classGetMethod(meshClass,"get_subMeshCount",0);
        getMaterials=il.classGetMethod(il.cRenderer,"get_sharedMaterials",0);
        setMaterials=il.classGetMethod(il.cRenderer,"set_sharedMaterials",1);
        copy=il.FindMethodWithParams(object,"Instantiate",1,"UnityEngine.Object");
        destroy=il.FindMethodWithParams(object,"Destroy",1,"UnityEngine.Object");
        setFloat=il.FindMethodWithParams(material,"SetFloat",2,"String","Single");
        setColor=il.FindMethodWithParams(material,"SetColor",2,"String","Color");
        getColor=il.FindMethodWithParams(material,"GetColor",1,"String");
        setTexture=il.FindMethodWithParams(material,"SetTexture",2,"String","Texture");
        auto* queue=il.classGetMethod(material,"get_renderQueue",0);
        auto* shader=il.classGetMethod(material,"get_shader",0);
        auto* texture=il.classGetMethod(material,"get_mainTexture",0);
        auto* has=il.FindMethodWithParams(material,"HasProperty",1,"String");
        auto* get=il.FindMethodWithParams(material,"GetTexture",1,"String");
        auto* number=il.FindMethodWithParams(material,"GetFloat",1,"String");
        if(!getMaterials||!setMaterials||!copy||!destroy||!setFloat||!setColor||!setTexture||!queue||
           !component||!sharedMesh||!subMeshes||!transform||!parent||!ordinal||!has)return;
        auto name=[&](void* o){return MotionPathToUtf8(LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,o)));};
        PhotographyLighting::VisitSceneComponents(il,mesh,scene,[&](void* r,void* go){
            auto* arr=il.Invoke(getMaterials,r);
            auto* pin=arr?il.gcNew(arr,true):nullptr;
            if(!pin)return;
            const auto count=il.arrayLength(arr);
            void* type[]{il.typeGetObject(il.classGetType(filter))};
            auto* mf=il.Invoke(component,go,type);
            auto* geometry=mf?il.Invoke(sharedMesh,mf):nullptr;
            const int subs=geometry?il.ReadValue<int>(subMeshes,geometry):0;
            const auto node=name(go);
            std::string path;
            for(auto* cur=il.Invoke(transform,go);cur;cur=il.Invoke(parent,cur))
                path="/"+std::to_string(il.ReadValue<int>(ordinal,cur,-1))+path;
            for(size_t i=0;i<count;++i){
                auto* mat=Items(arr)[i];
                if(!mat){++skipped;continue;}
                auto property=[&](const char* prop){
                    void* args[]{il.stringNew(prop)};
                    return il.ReadValue<bool>(has,mat,false,args);
                };
                if(meni && !timeline && property("_StageLightTimeline")){
                    void* key[]{il.stringNew("_StageLightTimeline")};
                    if(auto* tex=il.Invoke(get,mat,key))timeline=il.gcNew(tex,false);
                }
                // A generic show can reuse a converted stage under a different
                // file name. Check its actual shader before enabling a receiver.
                auto parameter=[&](const char* key){
                    void* args[]{il.stringNew(key)};
                    return il.ReadValue<float>(number,mat,0,args);
                };
                auto* program=property("_StageSkip")?il.Invoke(shader,mat):nullptr;
                const bool converted=program && name(program)=="GakuMotion/ExternalStageStatic";
                const float skip=converted?parameter("_StageSkip"):0.f;
                if(!Surface(il.ReadValue<int>(queue,mat,3000),skip) || targets.size()>=512 ||
                   subs<=0 || i>=size_t(subs)){++skipped;continue;}
                Target t;
                t.overlay=count==1 && subs==1;
                if(!t.overlay){
                    if(getColor)for(auto prop:{"_BaseColor","_Color"})
                        if(property(prop)){t.colorProperty=prop;break;}
                    if(!t.colorProperty){++skipped;continue;}
                }
                t.slot=i;
                t.name=node+" / "+name(mat);
                if(count>1)t.name+=" ["+std::to_string(i+1)+"]";
                t.key=path+":"+std::to_string(i)+":"+t.name;
                t.floor=t.nativeFloor=t.overlay && node.starts_with("MeniNativeGround_") &&
                    (meni || (converted && property("_StageGround") && parameter("_StageGround")>0));
                t.renderer=il.gcNew(r,false);
                t.original=il.gcNew(mat,false);
                if(!t.renderer || !t.original){
                    Free(il,t.renderer);Free(il,t.original);++skipped;continue;
                }
                if(auto* tex=il.Invoke(texture,mat))t.texture=il.gcNew(tex,false);
                targets.push_back(std::move(t));
            }
            il.gcFree(pin);
        });
        std::stable_sort(targets.begin(),targets.end(),[](const auto& a,const auto& b){
            if(a.floor!=b.floor)return a.floor>b.floor;
            return a.name!=b.name?a.name<b.name:a.key<b.key;
        });
    }
    bool Load(IL& il){
        if(prototype && tintPrototype)return true;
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
        auto loadMaterial=[&](const char* name,void*& handle){
            if(handle)return true;
            void* args[]{il.stringNew(name),il.typeGetObject(il.classGetType(material))};
            auto* mat=il.Invoke(load,il.gcTarget(bundle),args);
            auto* shader=il.FindClass("UnityEngine","Shader");
            auto* active=mat?il.Invoke(il.classGetMethod(material,"get_shader",0),mat):nullptr;
            if(!active||!shader||!il.ReadBool(il.classGetMethod(shader,"get_isSupported",0),active))return false;
            handle=il.gcNew(mat,false);
            return handle!=nullptr;
        };
        return loadMaterial("reflection.mat",prototype) && loadMaterial("tint.mat",tintPrototype);
    }

    void Destroy(IL& il,void*& handle){
        if(!handle)return;
        void* args[]{il.gcTarget(handle)};
        if(args[0])il.Invoke(destroy,nullptr,args);
        Free(il,handle);
    }
    bool Clone(IL& il,void* source,void*& handle){
        if(handle)return true;
        void* args[]{il.gcTarget(source)};
        auto* obj=il.Invoke(copy,nullptr,args);
        if(!obj)return false;
        if((handle=il.gcNew(obj,false)))return true;
        void* cleanup[]{obj};
        il.Invoke(destroy,nullptr,cleanup);
        return false;
    }
    using Color=std::array<float,4>;
    static Color Multiply(Color original,int rgb,int percent){
        for(int c=0;c<3;++c)original[c]*=((rgb>>(16-8*c))&255)*(percent/25500.f);
        return original;
    }
    static float Receiver(const Target& t){
        // The shared vertex program uses values above .5 for awning depth bias.
        return t.nativeFloor?-1.f:t.Receives()?t.value.receive*.0025f:0.f;
    }
    bool Configure(IL& il,Target& t){
        const auto& s=t.value;
        if(t.overlay && (s.Tinted() || t.NeedsPass()) && !Load(il))return false;
        auto paint=[&](void* handle,const char* key,Color color){
            void* args[]{il.stringNew(key),color.data()};
            return il.InvokeSetter(setColor,il.gcTarget(handle),args);
        };
        auto number=[&](void* handle,const char* key,float n){
            void* args[]{il.stringNew(key),&n};
            return il.InvokeSetter(setFloat,il.gcTarget(handle),args);
        };
        if(s.Tinted()){
            if(!Clone(il,t.overlay?tintPrototype:t.original,t.tint))return false;
            if(t.overlay){
                if(!number(t.tint,"_StageSkip",-2.f) ||
                   !paint(t.tint,"_StageGrade",Multiply({1,1,1,s.brightness*.01f},s.base,100)))return false;
            }else{
                // Rebase on the shared original after whole-stage grading.
                void* args[]{il.stringNew(t.colorProperty)};
                auto c=il.ReadValue<Color>(getColor,il.gcTarget(t.original),{NAN,NAN,NAN,NAN},args);
                for(auto v:c)if(!std::isfinite(v))return false;
                if(!paint(t.tint,t.colorProperty,Multiply(c,s.base,s.brightness)))return false;
            }
        }
        if(!t.NeedsPass())return true;
        if(!Clone(il,prototype,t.layer))return false;
        if(!paint(t.layer,"_StageGrade",Multiply({1,1,1,s.mode?s.gain*.01f:0.f},s.rgb,100)) ||
           !number(t.layer,"_StageSkip",float(s.mode-1)) ||
           !number(t.layer,"_StageGround",s.rough*.01f) ||
           !number(t.layer,"_StageAwningPalette",Receiver(t)) ||
           !number(t.layer,"_Cutoff",s.yaw*.017453293f) ||
           !number(t.layer,"_StageAmbientRow",s.tile*.01f))return false;
        if(s.mode>1){
            void* args[]{il.stringNew(s.mode==2?"_StageAmbientTimeline":"_MainTex"),
                il.gcTarget(s.mode==2?timeline:targets[s.source].texture)};
            if(!args[1] || !il.InvokeSetter(setTexture,il.gcTarget(t.layer),args))return false;
        }
        return true;
    }

    // Merge only our own slots into a fresh read. A Timeline, another
    // plugin or a second edited submesh may have changed the other slots.
    static bool Compose(std::vector<void*>& slots,size_t slot,void* original,void* tint,void* layer,
                        bool overlay,bool wantTint,bool wantLayer){
        if(!overlay){
            if(slot>=slots.size() || (slots[slot]!=original && (!tint || slots[slot]!=tint)))
                return !wantTint;
            slots[slot]=wantTint?tint:original;
            return true;
        }
        std::erase_if(slots,[&](void* p){return p && (p==tint || p==layer);});
        if(!wantTint && !wantLayer)return true;
        if(slots.size()!=1 || slots.front()!=original)return false;
        if(wantTint)slots.push_back(tint);
        if(wantLayer)slots.push_back(layer);
        return true;
    }
    bool Apply(IL& il,Target& t){
        const bool color=t.value.Tinted(),pass=t.NeedsPass();
        if(!color && !pass && !t.layer && !t.tint)return true;
        if(!Configure(il,t))return false;
        auto* r=il.gcTarget(t.renderer);
        auto* current=r?il.Invoke(getMaterials,r):nullptr;
        auto* pin=current?il.gcNew(current,true):nullptr;
        if(!pin)return false;
        auto matches=[&](void* arr,const auto& slots){
            return arr && il.arrayLength(arr)==slots.size() &&
                std::equal(slots.begin(),slots.end(),Items(arr));
        };
        std::vector<void*> slots(Items(current),Items(current)+il.arrayLength(current));
        bool ok=Compose(slots,t.slot,il.gcTarget(t.original),t.tint?il.gcTarget(t.tint):nullptr,
                        t.layer?il.gcTarget(t.layer):nullptr,t.overlay,color,pass);
        if(ok && !matches(current,slots)){
            auto* arr=il.arrayNew(material,slots.size());
            auto* protect=arr?il.gcNew(arr,true):nullptr;
            ok=protect!=nullptr;
            if(protect){
                for(size_t i=0;i<slots.size();++i)write(arr,Items(arr)+i,slots[i]);
                void* args[]{arr};
                ok=il.InvokeSetter(setMaterials,r,args) && matches(il.Invoke(getMaterials,r),slots);
                il.gcFree(protect);
            }
        }
        il.gcFree(pin);
        if(ok){
            if(!pass)Destroy(il,t.layer);
            if(!color)Destroy(il,t.tint);
        }
        return ok;
    }
    void Tick(IL& il,int grade=-1,int strength=0){
        const bool regrade=lastGrade!=grade || lastStrength!=strength;
        lastGrade=grade;lastStrength=strength;
        needsShadows=false;
        for(auto& t:targets){
            if((std::exchange(t.dirty,false) || (regrade && !t.overlay && t.tint)) && !Apply(il,t)){
                error=t.name+" 材质或网格已变化，无法写入。";
                t.value={};t.floor=t.nativeFloor;
                if(!Apply(il,t))error+=" 未能确认恢复，请重新载入场景。";
            }
            needsShadows|=t.nativeFloor || (t.Receives() && t.layer);
        }
    }
    void Clear(IL& il){
        for(auto& t:targets){
            t.value={};t.floor=t.nativeFloor;
            if(!Apply(il,t)){
                // Scene teardown may already have destroyed the renderer.
                Destroy(il,t.layer);Destroy(il,t.tint);
            }
            Free(il,t.original);Free(il,t.renderer);Free(il,t.texture);
        }
        Free(il,timeline);Free(il,prototype);Free(il,tintPrototype);
        if(bundle){
            bool unload=true;void* args[]{&unload};
            il.Invoke(il.mUnloadBundle,il.gcTarget(bundle),args);
            Free(il,bundle);
        }
        targets.clear();skipped=0;needsShadows=false;error.clear();
    }
    bool Edit(const GakuMotion::jsonlite::Value& data){
        if(data.BoolPath("reset",false)){
            for(auto& t:targets){t.value={};t.floor=t.nativeFloor;t.dirty=true;}
            error.clear();
            return true;
        }
        const int i=data.IntPath("index",-1);
        if(size_t(i)>=targets.size())return false;
        auto& selected=targets[i];
        if(data.StringPath("name","")!=selected.name ||
           (data.Find("key") && data.StringPath("key","")!=selected.key))return false;
        const bool floor=data.IntPath("floor",selected.floor)!=0;
        if((selected.nativeFloor && !floor) || (floor && !selected.overlay))return false;
        const bool group=data.BoolPath("floors",false) && selected.floor && floor;
        auto change=[&](Target& t,bool commit){
            auto s=t.value;
            s.mode=data.IntPath("mode",s.mode);
            s.source=data.IntPath("source",s.source);
            if(s.mode<0||s.mode>3||(s.mode && !t.overlay)||(s.mode==2 && (!timeline||!t.nativeFloor))||
                (s.mode==3 && (size_t(s.source)>=targets.size() || !targets[s.source].texture)))return false;
            auto update=[&](const char* field,int& v,int low,int high){
                v=std::clamp(data.IntPath(field,v),low,high);
            };
            update("gain",s.gain,0,200);
            update("rough",s.rough,0,100);
            update("tile",s.tile,25,400);
            update("yaw",s.yaw,-180,180);
            update("rgb",s.rgb,0,0xffffff);
            update("base",s.base,0,0xffffff);
            update("brightness",s.brightness,0,200);
            if(!t.nativeFloor)update("receive",s.receive,0,150);
            if(commit){t.value=s;t.floor=floor;t.dirty=true;}
            return true;
        };
        // A linked edit is atomic even if a lamp-only preset is unavailable
        // on one receiver. Omitted fields preserve each part's own settings.
        for(bool commit:{false,true})
            for(auto& t:targets)if((&t==&selected || (group && t.floor)) && !change(t,commit))return false;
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
            items+=R"({"name":)"+q(t.name)+R"(,"key":)"+q(t.key)+
                R"(,"floor":)"+n(t.floor)+R"(,"nativeFloor":)"+n(t.nativeFloor)+R"(,"lamps":)"+n(t.nativeFloor&&timeline)+
                R"(,"base":)"+n(s.base)+R"(,"brightness":)"+n(s.brightness)+R"(,"receive":)"+n(s.receive)+
                R"(,"tintable":1,"overlay":)"+n(t.overlay)+R"(,"tinted":)"+n(t.tint!=nullptr)+
                R"(,"texture":)"+n(t.texture!=nullptr)+R"(,"mode":)"+n(s.mode)+R"(,"source":)"+n(s.source)+
                R"(,"gain":)"+n(s.gain)+R"(,"rough":)"+n(s.rough)+R"(,"yaw":)"+n(s.yaw)+
                R"(,"tile":)"+n(s.tile)+R"(,"rgb":)"+n(s.rgb)+R"(,"pending":)"+n(t.dirty)+
                R"(,"attached":)"+n(t.layer!=nullptr)+"}";
        }
        return R"({"error":)"+q(error)+R"(,"skipped":)"+n(skipped)+R"(,"targets":[)"+items+"]}";
    }
};
}


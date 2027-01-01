#pragma once
#include "UnityStageRuntime.hpp"
#include <type_traits>

namespace GakuStage {

// A Live variation may ship separately from its timeline. Match by the
// authored paths and clip names. Never bake the selection into the bundle.
class NativeLiveOverride {
    using IL = UnityIl2CppBridge;
    void* (*klass)(void*){};
    void* (*field)(void*,const char*){};
    void* (*boxed)(void*,void*){};
    void* (*fieldType)(void*){};
    void* (*fromType)(void*){};
    int (*typeCode)(void*){};
    bool (*assignable)(void*,void*){};
    bool (*valueType)(void*){};
    void (*setObject)(void*,void*,void*){};
    struct Motion { void *asset, *slot, *previous; };
    std::vector<Motion> changes;
    std::map<std::wstring,bool> paths;
    std::map<std::pair<std::wstring,std::wstring>,void*> motions;
    void *trackType{}, *clipType{}, *arrayItem{}, *arrayClass{}, *source{};
    bool Resolve(IL& il) {
        auto module = GetModuleHandleW(L"GameAssembly.dll");
        auto load = [&](auto& fn, const char* name) {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(GetProcAddress(module, name));
            return fn != nullptr;
        };
        if (!module || !load(klass,"il2cpp_object_get_class") || !load(field,"il2cpp_class_get_field_from_name") ||
            !load(boxed,"il2cpp_field_get_value_object") || !load(fieldType,"il2cpp_field_get_type") ||
            !load(fromType,"il2cpp_class_from_type") || !load(typeCode,"il2cpp_type_get_type") ||
            !load(assignable,"il2cpp_class_is_assignable_from") || !load(valueType,"il2cpp_class_is_valuetype") ||
            !load(setObject,"il2cpp_field_set_value_object")) return false;
        trackType = il.FindClass("UnityEngine.Timeline","TrackAsset");
        clipType = il.FindClass("UnityEngine.Timeline","TimelineClip");
        arrayClass = il.FindClass("System","Array");
        if (!trackType || !clipType || !arrayClass || !il.classGetMethods) return false;
        // GetValue(Int32[]) is also present. Only accept a scalar index.
        void* it = nullptr;
        while (auto* m = il.classGetMethods(arrayClass,&it)) {
            if (std::string_view(il.methodGetName(m)) == "GetValue" && il.methodGetParamCount(m) == 1 &&
                typeCode(il.methodGetParam(m,0)) == 0x08) { arrayItem = m; break; }
        }
        return arrayItem != nullptr;
    }
    void* Member(void* item, const char* name) const {
        auto* f = item ? field(klass(item), name) : nullptr;
        return f ? boxed(f, item) : nullptr;
    }
    template<class F>
    bool Each(IL& il, void* list, F visit) const {
        if (!list) return false;
        auto* type = klass(list);
        const bool array = typeCode(il.classGetType(type)) == 0x1d;
        auto* item = array ? arrayItem : il.FindMethodWithParams(type,"get_Item",1,"Int32");
        const auto length = array ? il.arrayLength(list) :
            static_cast<uintptr_t>(il.ReadValue<int>(il.classGetMethod(type,"get_Count",0),list,-1));
        if (length > 4096 || !item) return false;
        auto* pin = il.gcNew(list,true);
        if (!pin) return false;
        bool ok = true;
        for (int i=0;ok && i<static_cast<int>(length);++i) {
            void* args[]{&i};
            auto* entry = il.Invoke(item,list,args);
            ok = entry && visit(entry);
        }
        il.gcFree(pin);
        return ok;
    }
    bool SetMotion(IL& il, void* asset, void* motion) {
        auto* f = asset ? field(klass(asset),"motion") : nullptr;
        auto* type = f ? fromType(fieldType(f)) : nullptr;
        if (!type || valueType(type) || !motion || !assignable(type,klass(motion))) return false;
        auto* previous = boxed(f,asset);
        if (previous == motion) return true;
        auto* pin = il.gcNew(asset,false);
        auto* old = previous ? il.gcNew(previous,false) : nullptr;
        if (!pin || (previous && !old)) {
            if (pin) il.gcFree(pin);
            if (old) il.gcFree(old);
            return false;
        }
        changes.push_back({pin,f,old});
        setObject(asset,f,motion);
        return boxed(f,asset) == motion;
    }
    using SetMute = std::function<bool(void*,bool)>;
    bool Visit(IL& il, void* track, const std::wstring& parent, bool actor, int depth, const SetMute& mute) {
        if (!track || depth > 24) return false;
        const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,track));
        const auto path = parent + L"/" + name;
        if (auto it = paths.find(path); it != paths.end()) {
            if (!mute(track,it->second)) return false;
            paths.erase(it);
        }
        if (actor && std::any_of(motions.begin(), motions.end(), [&](const auto& e){return e.first.first == name;})) {
            auto* clips = il.Invoke(il.classGetMethod(trackType,"get_clips",0),track);
            auto* display = il.classGetMethod(clipType,"get_displayName",0);
            auto* get = il.classGetMethod(clipType,"get_asset",0);
            if (!display || !get || !Each(il,clips,[&](void* c){
                auto label = LiveBundleMountRunner::ReadString(il.Invoke(display,c));
                auto hit = motions.find({name,label});
                if (hit == motions.end()) return true;
                if (!SetMotion(il,il.Invoke(get,c),hit->second)) return false;
                motions.erase(hit);
                return true;
            })) return false;
        }
        // Unity stores immediate children, including muted groups, in m_Children.
        auto* children = Member(track,"m_Children");
        return !children || Each(il,children,[&](void* child){return Visit(il,child,path,actor,depth+1,mute);});
    }
public:
    template<class F>
    bool VisitChildren(IL& il, void* track, F visit) {
        if (!track || (!arrayItem && !Resolve(il))) return false;
        return Each(il,Member(track,"m_Children"),visit);
    }

    void Release(IL& il) {
        for (auto it=changes.rbegin();it!=changes.rend();++it) {
            if (auto* asset=il.gcTarget(it->asset))
                setObject(asset,it->slot,it->previous ? il.gcTarget(it->previous) : nullptr);
            if (it->previous) il.gcFree(it->previous);
            il.gcFree(it->asset);
        }
        changes.clear();
        motions.clear();
        paths.clear();
        if (source) il.gcFree(source);
        source = nullptr;
    }
    bool Load(IL& il, const std::vector<void*>& dependencies, bool required) {
        if (!required) return true;
        auto* type = il.FindClass("Common.Live","CampusLiveOverrideAsset");
        auto* load = il.FindMethodWithParams(il.cAssetBundle,"LoadAllAssets",1,"System.Type");
        if (!type || !load || !Resolve(il)) return false;
        void* args[]{il.typeGetObject(il.classGetType(type))};
        if (!args[0]) return false;
        for (auto* pin:dependencies) {
            auto* bundle=il.gcTarget(pin);
            auto name=bundle ? LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,bundle)) : L"";
            if (!name.starts_with(L"loa_live_") || name.find(L"_change_")==std::wstring::npos) continue;
            auto* values=il.Invoke(load,bundle,args);
            if (!values || il.arrayLength(values)!=1) continue;
            auto* entry=*reinterpret_cast<void**>(static_cast<char*>(values)+32);
            if (!entry || !(source=il.gcNew(entry,false))) return false;
            auto readPaths=[&](const char* key,bool muted){
                return Each(il,Member(entry,key),[&](void* value) {
                    auto path=LiveBundleMountRunner::ReadString(value);
                    return !path.empty() && paths.emplace(path,muted).second;
                });
            };
            if (!readPaths("activeTrackNames",false) || !readPaths("muteTrackNames",true)) return false;
            return Each(il,Member(entry,"overrideActorMotionTracks"),[&](void* row){
                auto track=LiveBundleMountRunner::ReadString(Member(row,"trackName"));
                return !track.empty() && Each(il,Member(row,"clips"),[&](void* clip){
                    auto label=LiveBundleMountRunner::ReadString(Member(clip,"clipName"));
                    auto* motion=Member(clip,"motionDefine");
                    return !label.empty() && motion && motions.emplace(std::make_pair(track,label),motion).second;
                });
            });
        }
        return false;
    }
    bool Bind(IL& il, void* director, const std::wstring& name, void* getAsset, void* getRoots,
              void* getRoot, const SetMute& mute) {
        if (!source || (name!=L"Actor" && name!=L"Camera" && name!=L"Light" &&
                        name!=L"Effect" && name!=L"EquipmentController")) return true;
        auto* asset=il.Invoke(getAsset,director);
        const int count=asset ? il.ReadValue<int>(getRoots,asset,-1) : -1;
        if (count<0 || count>512) return false;
        for (int i=0;i<count;++i) {
            void* args[]{&i};
            if (!Visit(il,il.Invoke(getRoot,asset,args),name,name==L"Actor",0,mute)) return false;
        }
        return true;
    }
    bool Complete() const { return paths.empty() && motions.empty(); }
};
}

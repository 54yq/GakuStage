// The Photography manager owns the bundle, the scene handle and its root cache.
// Stage retires only the Unity scene, parking _envParts with Photography.
// Recreating the scene through SceneManager would leave the loader on the old handle.
struct PhotographyRoomLoader {
    using IL=UnityIl2CppBridge;
    void* loaderPin{};
    void* awaiterPin{};
    void *managerType{}, *loaderType{}, *sceneType{}, *taskType{}, *awaiterType{};
    void *loaderField{}, *sceneField{}, *sceneName{}, *reload{}, *getAwaiter{}, *completed{}, *finish{}, *none{};
    void* (*objectClass)(void*){};
    void* (*box)(void*,void*){};
    bool failed{};

    void Release(IL& il) {
        if(loaderPin) il.gcFree(loaderPin);
        loaderPin=nullptr;
    }
    void* Loader(IL& il,int owner) const {
        bool inactive=true;
        void* args[]{il.typeGetObject(il.classGetType(managerType)),&inactive};
        auto* list=args[0]?il.Invoke(il.mFindObjectsOfType,nullptr,args):nullptr;
        auto* pin=list?il.gcNew(list,true):nullptr;
        if(!pin) return nullptr;
        void* result=nullptr;
        auto** items=reinterpret_cast<void**>(static_cast<char*>(list)+32);
        for(uintptr_t i=0,n=il.arrayLength(list);i<n;++i){
            auto* obj=items[i];
            auto* go=obj?il.Invoke(il.mComponentGetGo,obj):nullptr;
            if(!go || il.ReadSceneHandle(go)!=owner) continue;
            if(result){result=nullptr;break;}
            auto* loader=box(loaderField,obj);
            if(!loader || objectClass(loader)!=loaderType){result=nullptr;break;}
            result=loader;
        }
        il.gcFree(pin);
        return result;
    }
    int Current(IL& il,void* loader) const {
        auto* scene=loader?box(sceneField,loader):nullptr;
        auto* raw=scene && objectClass(scene)==sceneType ? il.objectUnbox(scene):nullptr;
        return raw?*static_cast<int*>(raw):0;
    }
    bool Capture(IL& il,int owner,int room,std::wstring_view name) {
        if(awaiterPin) return false;
        Release(il);
        *this={};
        auto module=GetModuleHandleW(L"GameAssembly.dll");
        if(!module || !il.objectUnbox || !il.methodGetParam) return false;
        objectClass=reinterpret_cast<decltype(objectClass)>(GetProcAddress(module,"il2cpp_object_get_class"));
        box=reinterpret_cast<decltype(box)>(GetProcAddress(module,"il2cpp_field_get_value_object"));
        auto field=reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(module,"il2cpp_class_get_field_from_name"));
        auto result=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_method_get_return_type"));
        auto from=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_class_from_type"));
        if(!objectClass || !box || !field || !result || !from) return false;
        managerType=il.FindClass("Campus.Photography","PhotographySceneManager");
        loaderType=il.FindClass("Campus.Common","AssetBundleSceneLoader");
        sceneType=il.FindClass("UnityEngine.SceneManagement","Scene");
        taskType=il.FindClass("Cysharp.Threading.Tasks","UniTask");
        auto* token=il.FindClass("System.Threading","CancellationToken");
        if(!managerType || !loaderType || !sceneType || !taskType || !token) return false;
        loaderField=field(managerType,"_env3dLoader");
        sceneField=field(loaderType,"_currentScene");
        sceneName=il.classGetMethod(loaderType,"get_SceneName",0);
        reload=il.FindMethodWithParams(loaderType,"LoadSceneFromLoadedAssetBundleAsync",1,"CancellationToken");
        getAwaiter=il.classGetMethod(taskType,"GetAwaiter",0);
        none=il.classGetMethod(token,"get_None",0);
        if(!loaderField || !sceneField || !sceneName || !reload || !getAwaiter || !none ||
           from(result(none))!=token || from(result(reload))!=taskType || from(il.methodGetParam(reload,0))!=token)
            return false;
        awaiterType=from(result(getAwaiter));
        if(!awaiterType) return false;
        completed=il.classGetMethod(awaiterType,"get_IsCompleted",0);
        finish=il.classGetMethod(awaiterType,"GetResult",0);
        auto* loader=Loader(il,owner);
        if(!completed || !finish || !loader || Current(il,loader)!=room ||
           !StageVenueSession::MatchesRoomPath(name,ReadString(il.Invoke(sceneName,loader)))) return false;
        loaderPin=il.gcNew(loader,false);
        return loaderPin!=nullptr;
    }
    bool Owns(IL& il,int owner) const {
        auto* loader=loaderPin?il.gcTarget(loaderPin):nullptr;
        return loader && Loader(il,owner)==loader;
    }
    bool Start(IL& il,int owner,int oldRoom,std::wstring_view name) {
        if(awaiterPin || !Owns(il,owner)) return false;
        auto* loader=il.gcTarget(loaderPin);
        const int current=Current(il,loader);
        if((current && current!=oldRoom) ||
           !StageVenueSession::MatchesRoomPath(name,ReadString(il.Invoke(sceneName,loader)))) return false;
        auto* token=il.Invoke(none,nullptr);
        void* args[]{token?il.objectUnbox(token):nullptr};
        auto* task=args[0]?il.Invoke(reload,loader,args):nullptr;
        auto* awaiter=task && objectClass(task)==taskType?il.Invoke(getAwaiter,il.objectUnbox(task)):nullptr;
        if(!awaiter || objectClass(awaiter)!=awaiterType) return false;
        awaiterPin=il.gcNew(awaiter,true);
        return awaiterPin!=nullptr;
    }
    bool Pending(IL& il) {
        if(!awaiterPin) return false;
        auto* value=il.gcTarget(awaiterPin);
        auto* a=value?il.objectUnbox(value):nullptr;
        auto* status=a?il.Invoke(completed,a):nullptr;
        auto* ready=status?static_cast<bool*>(il.objectUnbox(status)):nullptr;
        if(ready && !*ready) return true;
        failed=!ready || !il.InvokeSetter(finish,a,nullptr);
        il.gcFree(awaiterPin);
        awaiterPin=nullptr;
        return false;
    }
} roomLoader;

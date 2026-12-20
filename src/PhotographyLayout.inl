// Included inside LiveBundleMountRunner. Scene handles are scoped to one Photography owner.
static std::wstring SceneField(UnityIl2CppBridge& il, void* method, int scene) {
    void* args[]{&scene};
    return ReadString(il.Invoke(method, nullptr, args));
}

static std::string Label(std::wstring_view text) {
    char utf8[768]{};
    const int n = WideCharToMultiByte(CP_UTF8,0,text.data(),int((std::min)(text.size(),size_t(180))),
        utf8,sizeof(utf8),nullptr,nullptr);
    for (int i=0; i<n; ++i) if (static_cast<unsigned char>(utf8[i])<32) utf8[i]='?';
    return std::string(utf8,n);
}

static void TraceLayout(GakuLogService* log, const std::string& text) {
    if (log && log->write)
        log->write(log->context, GAKU_LOG_INFO, ("[GakuStage][PhotographyLayout] " + text).c_str());
}

static void TraceScenes(UnityIl2CppBridge& il, GakuLogService* log, int owner, int active) {
    const int n = il.ReadValue<int>(il.mSceneCount, nullptr);
    TraceLayout(log, "sceneCount=" + std::to_string(n) + " owner=" + std::to_string(owner) +
        " active=" + std::to_string(active) + " pathApi=" + std::to_string(il.mSceneGetPath != nullptr));
    for (int i = 0; i < n; ++i) {
        void* index[]{&i};
        int id = il.ReadValue<int>(il.mSceneAt, nullptr, 0, index);
        void* arg[]{&id};
        auto path = SceneField(il, il.mSceneGetPath, id);
        const bool absolute = path.starts_with(L"/") || path.starts_with(L"\\") || path.find(L':') != path.npos;
        if (absolute) path = path.substr(path.find_last_of(L"/\\") + 1);
        TraceLayout(log, "handle=" + std::to_string(id) + " name=" + Label(SceneField(il,il.mSceneGetName,id)) +
            " path=" + Label(path) +
            " loaded=" + (il.mSceneLoaded ? (il.ReadValue<bool>(il.mSceneLoaded,nullptr,false,arg) ? "1" : "0") : "?"));
    }
}


// Read-only snapshot on failure. Never toggle components or retain Unity objects.
static void TracePhotography(UnityIl2CppBridge& il, int owner, GakuLogService* log) {
    if (!owner || !log || !log->write) return;
    auto* goClass=il.FindClass("UnityEngine","GameObject");
    auto* transform=il.FindClass("UnityEngine","Transform");
    auto* behaviour=il.FindClass("UnityEngine","Behaviour");
    auto* enabled=behaviour ? il.classGetMethod(behaviour,"get_isActiveAndEnabled",0) : nullptr;
    auto* getTransform=goClass ? il.classGetMethod(goClass,"get_transform",0) : nullptr;
    auto* parent=transform ? il.classGetMethod(transform,"get_parent",0) : nullptr;
    auto count=[&](void* type, void* getter) {
        if (!type || !getter) return -1;
        bool inactive=false;
        void* args[]{il.typeGetObject(il.classGetType(type)), &inactive};
        auto* list=args[0] ? il.Invoke(il.mFindObjectsOfType,nullptr,args) : nullptr;
        auto* pin=list ? il.gcNew(list,true) : nullptr;
        if (!pin) return -1;
        auto** entries=reinterpret_cast<void**>(static_cast<char*>(list)+32);
        int total=0;
        std::vector<std::wstring> roots;
        for (uintptr_t i=0,n=il.arrayLength(list);i<n;++i) {
            auto* component=entries[i];
            auto* go=component ? il.Invoke(il.mComponentGetGo,component) : nullptr;
            if (!go || il.ReadSceneHandle(go)!=owner || !il.ReadBool(getter,component)) continue;
            ++total;
            if (type!=il.cRenderer || !getTransform || !parent || !il.mObjectGetName || roots.size()>=16) continue;
            auto* root=il.Invoke(getTransform,go);
            for (int depth=0;root && depth<80;++depth) {
                auto* next=il.Invoke(parent,root);
                if (!next) break;
                root=next;
            }
            auto name=root ? ReadString(il.Invoke(il.mObjectGetName,root)) : std::wstring{};
            if (!name.empty() && std::find(roots.begin(),roots.end(),name)==roots.end()) roots.push_back(name);
        }
        il.gcFree(pin);
        for (const auto& root:roots) TraceLayout(log,"rendererRoot="+Label(root));
        return total;
    };
    const int actors=count(il.FindClass("Campus.Common","CampusActorController"),enabled);
    const int cameras=count(il.FindClass("UnityEngine","Camera"),enabled);
    const int renderers=count(il.cRenderer,il.mRendererGetEnabled);
    TraceLayout(log,"owner="+std::to_string(owner)+" actors="+std::to_string(actors)+
        " cameras="+std::to_string(cameras)+" renderers="+std::to_string(renderers));
}

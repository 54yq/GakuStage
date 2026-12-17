#pragma once
#include <functional>
#include <mutex>
#include <unordered_map>
namespace GakuStage {
// IssuePluginEvent passes an integer, not a raw Session pointer. A delayed
// callback can only claim its own transfer, even after a stop or scene change.
class MovieRenderEvents {
    using Fn=void(__stdcall*)(int);
    inline static std::mutex gate;
    inline static std::unordered_map<int,std::function<void()>> events;
    inline static unsigned serial{};
    std::array<int,5> ids{};
    void* issue{};
    static void __stdcall Render(int id) noexcept{
        std::function<void()> run;
        {
            std::lock_guard lock(gate);
            auto found=events.find(id);
            if(found==events.end())return;
            run=std::move(found->second);events.erase(found);
        }
        run();
    }
public:
    winrt::com_ptr<ID3D11Texture2D> source;
    std::shared_ptr<std::atomic<bool>> observed=std::make_shared<std::atomic<bool>>(false);
    ~MovieRenderEvents(){
        std::lock_guard lock(gate);
        for(int id:ids)if(id)events.erase(id);
    }
    bool Post(UnityIl2CppBridge& il,unsigned slot,std::function<void()> run){
        if(!issue || !il.OnRuntimeThread() || slot>=ids.size())return false;
        int id{};
        {
            std::lock_guard lock(gate);
            if(ids[slot])events.erase(ids[slot]);
            id=int(0x40000000u|(++serial&0x3fffffffu));ids[slot]=id;
            events.emplace(id,std::move(run));
        }
        Fn fn=&Render;
        void* args[]{&fn,&id};void* ex{};
        il.runtimeInvoke(issue,nullptr,args,&ex);
        if(!ex)return true;
        std::lock_guard lock(gate);events.erase(id);return false;
    }
    bool Connect(UnityIl2CppBridge& il,void* texture){
        if(!texture || !il.OnRuntimeThread())return false;
        auto* sys=il.FindClass("UnityEngine","SystemInfo");
        auto* gl=il.FindClass("UnityEngine","GL");
        auto* type=il.FindClass("UnityEngine","Texture");
        if(!sys || !gl || !type ||
           il.ReadValue<int>(il.classGetMethod(sys,"get_graphicsDeviceType",0),nullptr,-1)!=2)return false;
        issue=il.classGetMethod(gl,"IssuePluginEvent",2);
        if(!issue)return false;
        // Resolve once on the recording-owned RT, never once per frame.
        auto* native=il.ReadValue<IUnknown*>(il.classGetMethod(type,"GetNativeTexturePtr",0),texture,nullptr);
        if(!native || FAILED(native->QueryInterface(__uuidof(ID3D11Texture2D),source.put_void())))return false;
        if(Post(il,4,[signal=observed]{signal->store(true);}))return true;
        source=nullptr;return false;
    }
};
}

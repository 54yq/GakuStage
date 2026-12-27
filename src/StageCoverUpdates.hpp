#pragma once
#include "NativeOctoDownload.hpp"
#include "StageResourceVersion.hpp"
#include "StagePhoto.hpp"
#include <deque>
#include <map>
#include <set>

namespace GakuStage {

// Read the installed catalog, including vocal options from newer resource packs.
// Only a validated Octo content ID can become a cache filename.
class StageCoverUpdates {
    friend struct StageCoverTest;
    using Path = std::filesystem::path;
    using Value = GakuMotion::jsonlite::Value;
    struct Check {
        std::string resource, key, bundled;
        int attempts{};
    };
    struct Source {
        Path path;
        std::string digest;
    };
    std::deque<Check> pending;
    std::map<std::string,std::string> published;
    NativeOctoDownload::Ticket ticket;
    Source source;
    std::future<bool> writer;
    int database{}, revision{};
    uint64_t next{}, retryScan{};
    bool finished{};
    Path folder;
    std::string json = "{}";

    static bool Code(const std::string& s) {
        return s.size()==4 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz")==s.npos;
    }
    static bool Safe(const std::string& s) {
        return !s.empty() && s.size()<120 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")==s.npos;
    }
    static bool Read(const Path& file, Value& value) {
        std::ifstream in(file,std::ios::binary|std::ios::ate);
        if(!in || in.tellg()<=0 || in.tellg()>4*1024*1024) return false;
        std::string text(size_t(in.tellg()),'\0'), error;
        in.seekg(0);
        return in.read(text.data(),text.size()) && GakuMotion::jsonlite::ParseText(text,value,error);
    }
    bool Plan(const Path& ui) {
        Value catalog, versions;
        if(!Read(ui/L"native_live_stages.json",catalog)) return false;
        auto* stages=catalog.Find("stages");
        auto* sources=catalog.Find("coverSources");
        if(!stages || !sources || !sources->IsObject()) return false;
        Read(ui/L"native_performance_versions.json",versions);
        std::set<std::string> singers;
        if(auto* list=catalog.Find("coverSingers"))
            for(auto& v:list->arrayItems) if(Code(v.stringValue)) singers.insert(v.stringValue);
        for(auto& [id,options]:versions.objectMembers) for(auto& v:options.arrayItems) {
            auto voice=v.StringPath("id","");
            if(voice.starts_with("vocal-") && Code(voice.substr(6))) singers.insert(voice.substr(6));
        }
        std::map<std::string,std::string> base;
        for(auto& [name,v]:sources->objectMembers) base[name]=v.stringValue;
        std::set<std::string> keys;
        auto add=[&](std::string resource,std::string key) {
            if(!Safe(resource)||!Safe(key)||!keys.insert(key).second) return;
            pending.push_back({resource,key,base[resource]});
        };
        if(auto* cards=catalog.Find("endings")) for(auto& card:cards->arrayItems)
            if(auto* choices=card.Find("endingChoices")) for(auto& v:choices->arrayItems) {
                auto name=v.StringPath("thumbnailAssetId","");
                auto actor=v.StringPath("actor","");
                if(Code(actor)) singers.insert(actor);
                if(name.starts_with("img_general_live_music-")) {
                    auto formal=name;
                    if(formal.ends_with("-before")) formal.resize(formal.size()-7);
                    add(formal,name);
                }
            }
        for(auto& stage:stages->arrayItems) {
            auto id=stage.StringPath("id","");
            auto music=stage.StringPath("musicId","");
            if(music.starts_with("music-char-") || music.starts_with("music-unit-")) {
                add("img_general_music_jacket_"+music.substr(6),id+"_jacket");
                if(music.starts_with("music-char-"))
                    add("img_general_live_"+music+"_true-end",id+"_live");
            }
            auto primary=catalog.StringPath("defaultCoverSingers."+id,"");
            for(std::string group:{"all","unit"}) {
                auto prefix="env_3d_live_"+group;
                if(!id.starts_with(prefix)||id.size()<prefix.size()+4||id[prefix.size()+3]!='-') continue;
                auto number=id.substr(prefix.size(),3);
                if(number.find_first_not_of("0123456789")!=number.npos) continue;
                for(auto& actor:singers) {
                    auto suffix=group+"-"+actor+"-"+number;
                    add("img_general_music_jacket_"+suffix,id+"_"+actor+"_jacket");
                    add("img_general_live_music-"+suffix+"_true-end",id+(primary==actor?"":"_"+actor)+"_live");
                }
            }
        }
        folder=ui/L"covers";
        return !pending.empty();
    }

    // Same storage lookup as StageOctoCacheRepair. A missing future singer is normal.
    static bool Lookup(UnityIl2CppBridge& il,const std::string& name,Source& result) {
        auto* octo=il.FindClass("Octo","OctoManager");
        if(!octo || !il.objectGetClass) return false;
        auto* loader=il.Invoke(il.classGetMethod(octo,"get_AssetBundleLoader",0),nullptr);
        if(!loader) return false;
        auto* cls=il.objectGetClass(loader);
        auto* find=il.classGetMethod(cls,"GetItemByName",1);
        if(!find) return false;
        void* args[]{il.stringNew(name.c_str())};
        auto* item=il.Invoke(find,loader,args);
        if(!item) return true;
        void* entry[]{item};
        auto* bucket=il.Invoke(il.classGetMethod(cls,"GetStorageBucket",1),loader,entry);
        auto* file=il.Invoke(il.classGetMethod(cls,"GetStorageFileName",1),loader,entry);
        auto* manager=il.Invoke(il.classGetMethod(octo,"get_Caching",0),nullptr);
        if(!bucket || !file || !manager) return false;
        auto* storage=il.Invoke(il.classGetMethod(il.objectGetClass(manager),"get_StorageCaching",0),manager);
        if(!storage) return false;
        auto* type=il.objectGetClass(storage);
        if(!il.ReadBool(il.classGetMethod(type,"get_IsReady",0),storage)) return false;
        void* location[]{bucket,file};
        result.path=LiveBundleMountRunner::ReadString(il.Invoke(il.classGetMethod(type,"GetStorageFilePath",2),storage,location));
        result.digest=result.path.filename().string();
        return result.digest.size()==32 && result.digest.find_first_not_of("0123456789abcdef")==std::string::npos;
    }

    static bool CopyTexture(UnityIl2CppBridge& il,void* texture,StagePhoto& image) {
        auto* rt=il.FindClass("UnityEngine","RenderTexture");
        auto* tex=il.FindClass("UnityEngine","Texture");
        auto* graphics=il.FindClass("UnityEngine","Graphics");
        if(!rt || !tex || !graphics || !texture) return false;
        int w=il.ReadValue<int>(il.classGetMethod(tex,"get_width",0),texture);
        int h=il.ReadValue<int>(il.classGetMethod(tex,"get_height",0),texture);
        if(w<64 || h<64 || w>4096 || h>4096 || w<h || w>h*3) return false;
        auto* get=il.classGetMethod(rt,"get_active",0);
        auto* set=il.classGetMethod(rt,"set_active",1);
        auto* acquire=il.FindMethodWithParams(rt,"GetTemporary",2,"Int32","Int32");
        if(!acquire) acquire=il.FindMethodWithParams(rt,"GetTemporary",3,"Int32","Int32");
        if(!acquire) acquire=il.FindMethodWithParams(rt,"GetTemporary",4,"Int32","Int32");
        auto* release=il.classGetMethod(rt,"ReleaseTemporary",1);
        auto* blit=il.FindMethodWithParams(graphics,"Blit",2,"UnityEngine.Texture","UnityEngine.RenderTexture");
        if(!get || !set || !acquire || !release || !blit) return false;
        void* ex=nullptr;
        auto* old=il.runtimeInvoke(get,nullptr,nullptr,&ex);
        if(ex) return false;
        int depth=0, argb32=0;
        void* dims[]{&w,&h,&depth,&argb32};
        auto* temp=il.Invoke(acquire,nullptr,dims);
        if(!temp) return false;
        void* draw[]{texture,temp};
        il.runtimeInvoke(blit,nullptr,draw,&ex);
        bool ok=!ex;
        void* restore[]{old};
        ex=nullptr;
        il.runtimeInvoke(set,nullptr,restore,&ex);
        void* freeArgs[]{temp};
        try { ok=ok && !ex && il.Invoke(get,nullptr)==old && image.ReadClean(il,temp); }
        catch(...) { il.Invoke(release,nullptr,freeArgs); throw; }
        il.Invoke(release,nullptr,freeArgs);
        return ok;
    }

    bool Extract(UnityIl2CppBridge& il,const Check& check,const Path& target) {
        std::error_code ec;
        auto size=std::filesystem::file_size(source.path,ec);
        if(ec || size<256 || size>32*1024*1024) return false;
        char signature[7];
        if(!std::ifstream(source.path,std::ios::binary).read(signature,7)) return false;
        bool masked=std::memcmp(signature,"UnityFS",7)!=0;
        if(!LiveBundleMountRunner::VerifyOctoFile(source.path,size,source.digest,masked,true)) return false;
        auto* type=il.FindClass("UnityEngine","Texture2D");
        auto* all=il.FindMethodWithParams(il.cAssetBundle,"LoadAllAssets",1,"System.Type");
        if(!all || !type || !il.arrayLength) return false;
        LiveBundleMountRunner loader;
        auto utf8=source.path.u8string();
        std::string path(utf8.begin(),utf8.end());
        void* bundle=nullptr;
        if(masked) loader.OpenMaskedBundle(il,path,check.resource,&bundle);
        else {
            void* args[]{il.stringNew(path.c_str())};
            bundle=il.Invoke(il.FindMethodWithParams(il.cAssetBundle,"LoadFromFile",1,"String"),nullptr,args);
        }
        // Never unload a bundle owned by another consumer.
        if(!bundle) return false;
        struct Owned {
            UnityIl2CppBridge& il;
            void* bundle;
            ~Owned(){ bool yes=true; void* args[]{&yes}; il.Invoke(il.mUnloadBundle,bundle,args); }
        } owned{il,bundle};
        void* args[]{il.typeGetObject(il.classGetType(type))};
        auto* list=il.Invoke(all,bundle,args);
        if(!list || il.arrayLength(list)!=1) return false;
        StagePhoto image;
        if(!CopyTexture(il,reinterpret_cast<void**>(list)[4],image)) return false;
        if(check.key.ends_with("_jacket") ? image.w!=image.h : image.w<=image.h) return false;
        writer=std::async(std::launch::async,[target,w=image.w,h=image.h,pixels=std::move(image.pixels)]{
            auto tmp=target;
            tmp+=L".part";
            std::error_code ec;
            std::filesystem::create_directories(target.parent_path(),ec);
            if(!ec && ScreenshotManager::WicWriter::WritePngRgba(tmp,w,h,pixels.data(),false) &&
               MoveFileExW(tmp.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) return true;
            std::filesystem::remove(tmp,ec);
            return false;
        });
        return true;
    }

    void Publish(const std::string& key,const std::string& digest) {
        if(digest.empty()) {
            if(!published.erase(key)) return;
        } else published[key]=digest;
        json="{";
        for(auto& [name,value]:published) {
            if(json.size()>1) json+=",";
            json+="\""+name+"\":\""+value+"\"";
        }
        json+="}";
    }
    static bool Present(const Path& file,bool png) {
        std::ifstream in(file,std::ios::binary);
        char head[12];
        if(!in.read(head,12)) return false;
        return png ? !std::memcmp(head,"\x89PNG\r\n\x1a\n",8) :
            !std::memcmp(head,"RIFF",4) && !std::memcmp(head+8,"WEBP",4);
    }
    void Complete(bool ok,uint64_t now,GakuLogService* log) {
        auto check=std::move(pending.front());
        pending.pop_front();
        ticket.reset();
        if(log && log->write && (!ok || !source.digest.empty())) {
            auto line=std::string("[GakuStage] Cover ")+(ok?"ready: ":"retry: ")+check.resource+" "+source.digest;
            log->write(log->context,ok?GAKU_LOG_INFO:GAKU_LOG_WARNING,line.c_str());
        }
        if(!ok) {
            if(++check.attempts<3) pending.push_back(std::move(check));
            else retryScan=now+300000;
        }
        source={};
        next=now+(ok?100:1000);
    }
public:
    const std::string& Json() const { return json; }
    void Shutdown() {
        if(writer.valid()) writer.wait();
        ticket.reset();
    }
    void Tick(UnityIl2CppBridge& il,const StageResourceVersion& version,const std::wstring& ui,
              uint64_t now,GakuLogService* log) {
        if(!version.revision || !version.database || now<next || !il.ready) return;
        try {
            if(writer.valid()) {
                if(writer.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
                bool ok=writer.get();
                if(ok && database==version.database && revision==version.revision)
                    Publish(pending.front().key,source.digest);
                Complete(ok,now,log);
                return;
            }
            if(database!=version.database || revision!=version.revision ||
               (pending.empty() && retryScan && now>=retryScan)) {
                ticket.reset(); source={}; pending.clear();
                retryScan=0; finished=false;
                if(!Plan(ui)) { next=now+30000; return; }
                database=version.database; revision=version.revision;
                if(log && log->write) log->write(log->context,GAKU_LOG_INFO,
                    ("[GakuStage] Cover scan Rev "+std::to_string(revision)+" candidates="+std::to_string(pending.size())).c_str());
            }
            for(int budget=0;budget<4 && !pending.empty();++budget) {
                auto& check=pending.front();
                if(!ticket) {
                    source={};
                    if(!Lookup(il,check.resource,source)) { Complete(false,now,log); return; }
                    if(source.digest.empty()) { Publish(check.key,""); pending.pop_front(); continue; }
                    bool ending=check.key.starts_with("img_general_");
                    if(check.bundled==source.digest && Present(folder/(check.key+(ending?".png":".webp")),ending)) {
                        Publish(check.key,"");
                        pending.pop_front(); continue;
                    }
                    if(Present(folder/("octo-"+source.digest+".png"),true)) {
                        Publish(check.key,source.digest);
                        pending.pop_front(); continue;
                    }
                    ticket=NativeOctoDownload::Start(il,{check.resource},true);
                }
                auto done=NativeOctoDownload::Poll(il,ticket);
                if(!done) { next=now+100; return; }
                if(!*done || !Extract(il,check,folder/("octo-"+source.digest+".png"))) Complete(false,now,log);
                return;
            }
            if(pending.empty() && !finished) {
                if(log && log->write) log->write(log->context,GAKU_LOG_INFO,
                    ("[GakuStage] Cover scan finished, active="+std::to_string(published.size())+
                     (retryScan?", retry scheduled":"")).c_str());
                finished=true;
            }
        } catch(...) {
            if(!pending.empty()) Complete(false,now,log);
            else next=now+30000;
        }
    }
};
} // namespace GakuStage

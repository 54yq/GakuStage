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
        std::string resource, key;
        int attempts{};
        bool checked{};
    };
    struct Source {
        Path path;
        std::string digest;
    };
    std::deque<Check> pending, discovery;
    std::map<std::string,std::string> resources;
    std::vector<std::string> visible;
    std::set<std::string> extras, unavailable;
    bool dirty=true;
    std::map<std::string,std::string> published;
    NativeOctoDownload::Ticket ticket;
    Source source;
    std::future<bool> writer;
    int database{}, revision{};
    uint64_t next{}, retryScan{};
    bool finished{};
    Path folder;
    std::deque<std::string> audit;
    std::set<std::wstring> retained;
    // Reuse the bounded idle audit. Never walk the cache from a status call.
    std::map<std::string,std::vector<std::string>> aliases;
    std::map<std::wstring,std::vector<std::string>> byDigest;
    std::string localIndex;
    std::map<std::string,std::string> diskHits;
    std::future<void> saving;
    uint64_t saveAfter{};
    bool indexDirty{};
    std::deque<std::string> probe;
    bool indexReady{};
    std::filesystem::directory_iterator files;
    bool auditing{}, auditStarted{};
    size_t removed{}, skipped{};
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
        resources.clear(); extras.clear(); unavailable.clear(); discovery.clear();
        for(auto& [key,value]:sources->objectMembers) {
            auto& name=value.stringValue;
            if(!Safe(key) || !Safe(name) ||
               !(name.starts_with("img_general_music_jacket_") || name.starts_with("img_general_live_music-")))
                return false;
            resources.emplace(key,name);
        }
        // Probe names only for singers not yet represented in the catalog.
        auto add=[&](std::string resource,std::string key) {
            if(Safe(resource) && Safe(key) && !resources.contains(key))
                discovery.push_back({resource,key});
        };
        for(auto& stage:stages->arrayItems) {
            auto id=stage.StringPath("id","");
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
        audit.clear(); retained.clear(); files={};
        auditing=auditStarted=false;
        removed=skipped=0;
        return !resources.empty();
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

    static bool Plain(const Path& path,bool directory) {
        auto flags=GetFileAttributesW(path.c_str());
        return flags!=INVALID_FILE_ATTRIBUTES && !(flags&FILE_ATTRIBUTE_REPARSE_POINT) &&
            bool(flags&FILE_ATTRIBUTE_DIRECTORY)==directory;
    }
    void BeginAudit() {
        aliases.clear();
        byDigest.clear();
        localIndex="{";
        diskHits.clear();
        indexReady=false;
        // Include discovered singers before deciding that a digest is orphaned.
        if(!Plain(folder,true)) return;
        std::set<std::string> unique;
        for(auto& [key,name]:resources) {
            unique.insert(name);
            aliases[name].push_back(key);
        }
        audit.assign(unique.begin(),unique.end());
        auditing=!audit.empty();
    }
    bool Obsolete(const Path& file) const {
        auto name=file.filename().wstring();
        if(name.size()!=41 || !name.starts_with(L"octo-") || !name.ends_with(L".png")) return false;
        auto id=name.substr(5,32);
        return id.find_first_not_of(L"0123456789abcdef")==id.npos &&
            !retained.contains(id);
    }
    template<class Resolve>
    void AuditStep(Resolve resolve,GakuLogService* log) {
        if(!auditing) return;
        try {
            for(int n=0;n<3 && !audit.empty();++n) {
                Source hit;
                if(!resolve(audit.front(),hit) || hit.digest.empty()) {
                    auditing=false;
                    if(log && log->write) log->write(log->context,GAKU_LOG_WARNING,
                        "[GakuStage] Cover cleanup skipped: incomplete Octo metadata");
                    return;
                }
                retained.emplace(hit.digest.begin(),hit.digest.end());
                auto& keys=byDigest[std::wstring(hit.digest.begin(),hit.digest.end())];
                auto& names=aliases.at(audit.front());
                keys.insert(keys.end(),names.begin(),names.end());
                audit.pop_front();
                if(audit.empty() && Plain(folder,true)) files=std::filesystem::directory_iterator(folder);
            }
            if(!audit.empty()) return;
            const std::filesystem::directory_iterator end;
            for(int n=0;n<3 && files!=end;++n) {
                auto file=files->path();
                ++files;
                const auto name=file.filename().wstring();
                if(name.size()==41 && name.starts_with(L"octo-") && name.ends_with(L".png")) {
                    const auto id=name.substr(5,32);
                    if(auto found=byDigest.find(id); found!=byDigest.end() && Plain(file,false) && Present(file)) {
                        for(auto& key:found->second) {
                            diskHits[key]=file.filename().string().substr(5,32);
                            if(localIndex.size()>1) localIndex+=",";
                            localIndex+="\""+key+"\":\""+file.filename().string().substr(5,32)+"\"";
                        }
                        byDigest.erase(found);
                        continue;
                    }
                }
                if(!Obsolete(file)) continue;
                std::error_code ec;
                if(Plain(folder,true) && Plain(file,false) && std::filesystem::hard_link_count(file,ec)==1 &&
                   !ec && std::filesystem::remove(file,ec)) ++removed;
                else ++skipped;
            }
            if(files!=end) return;
            auditing=false;
            localIndex+="}";
            indexReady=indexDirty=true;
            aliases.clear();
            byDigest.clear();
            if(log && log->write) log->write(log->context,GAKU_LOG_INFO,
                ("[GakuStage] Cover cleanup digests="+std::to_string(retained.size())+
                 " removed="+std::to_string(removed)+" skipped="+std::to_string(skipped)).c_str());
            retained.clear();
        } catch(...) {
            auditing=false; // Maintenance must never fail a visible request.
        }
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

    void Refresh() {
        json="{";
        auto append=[&](const std::string& name,const std::string& value){
            if(json.size()>1) json+=",";
            json+="\""+name+"\":\""+value+"\"";
        };
        for(auto& key:visible) if(published.contains(key)) append(key,published.at(key));
        for(auto& key:extras)
            if(!published.contains(key) || std::find(visible.begin(),visible.end(),key)==visible.end())
                append(key,"available");
        json+="}";
    }
    // Cache metadata lives beside the UI, outside the release ZIP. Saving it
    // never blocks the render thread or changes any PNG / user configuration.
    void SaveIndex(uint64_t now) {
        if (!indexDirty || !indexReady || now<saveAfter ||
            (saving.valid() && saving.wait_for(std::chrono::seconds(0))!=std::future_status::ready)) return;
        for (const auto& [key,hash]:published) diskHits[key]=hash;
        std::string data=R"({"revision":")"+std::to_string(database)+"-"+std::to_string(revision)+R"(","entries":{)";
        bool first=true;
        for (const auto& [key,hash]:diskHits) {
            if (!first) data+=',';
            first=false;
            data+='"'+key+"\":\""+hash+'"';
        }
        data+="}}";
        auto path=folder.parent_path()/L"stage-cover-index.json";
        saving=std::async(std::launch::async,[path,data=std::move(data)]{
            if (!Plain(path.parent_path(),true)) return;
            auto tmp=path.wstring()+L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
            HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if (h==INVALID_HANDLE_VALUE) return;
            DWORD n{};
            bool ok=WriteFile(h,data.data(),DWORD(data.size()),&n,nullptr) && n==data.size();
            CloseHandle(h);
            if (!ok || !MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING)) DeleteFileW(tmp.c_str());
        });
        indexDirty=false;
        saveAfter=now+1500;
    }

    void Publish(const std::string& key,const std::string& digest) {
        if(digest.empty()) published.erase(key);
        else {
            published[key]=digest;
            auto hit=diskHits.find(key);
            if(hit==diskHits.end() || hit->second!=digest) indexDirty=true;
        }
        Refresh();
    }
    // An outstanding network request must not hide cached hits after a scroll,
    // cover switch or panel reload. Never start a download from this pass.
    template<class Resolve>
    void ProbeCached(Resolve resolve) {
        for(int i=0;i<8 && !probe.empty();++i) {
            auto key=std::move(probe.front());
            probe.pop_front();
            if(published.contains(key) || !resources.contains(key)) continue;
            Source hit;
            if(!resolve(resources.at(key),hit) || hit.digest.empty()) continue;
            const auto path=folder/("octo-"+hit.digest+".png");
            if(Plain(folder,true) && Plain(path,false) && Present(path)) Publish(key,hit.digest);
        }
    }
    static bool Present(const Path& file) {
        char head[8]{};
        return std::ifstream(file,std::ios::binary).read(head,8) && !std::memcmp(head,"\x89PNG\r\n\x1a\n",8);
    }
    void Schedule() {
        // Keep the in-flight job pinned. Drop scrolled-away work before starting another transfer.
        std::deque<Check> queue;
        if(!pending.empty() && (ticket || writer.valid())) queue.push_back(pending.front());
        for(auto& key:visible) {
            if(!resources.contains(key) || unavailable.contains(key) || published.contains(key) ||
               (!queue.empty() && queue.front().key==key)) continue;
            auto old=std::find_if(pending.begin(),pending.end(),[&](auto& item){return item.key==key;});
            queue.push_back(old==pending.end()?Check{resources.at(key),key}:*old);
        }
        pending.swap(queue);
        dirty=false;
        finished=pending.empty();
        Refresh();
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
            else { unavailable.insert(check.key); retryScan=now+300000; }
        }
        source={};
        next=now+(ok?100:1000);
    }
public:
    void Want(const Value* keys) {
        if(!keys || !keys->IsArray()) return;
        std::vector<std::string> list;
        std::set<std::string> seen;
        for(auto& value:keys->arrayItems) {
            auto& key=value.stringValue;
            if(Safe(key) && seen.insert(key).second) list.push_back(key);
            if(list.size()==160) break;
        }
        if(list!=visible) {
            visible=std::move(list);
            dirty=true;
            if(ticket || writer.valid()) probe.assign(visible.begin(),visible.end());
        }
    }
    const std::string& Json() const { return json; }
    const std::string& Json(const StageResourceVersion& version) const {
        static const std::string empty="{}";
        return database==version.database && revision==version.revision ? json : empty;
    }
    const std::string* LocalIndex(const StageResourceVersion& version) const {
        return indexReady && database==version.database && revision==version.revision ? &localIndex : nullptr;
    }
    void Shutdown() {
        if(writer.valid()) writer.wait();
        if(saving.valid()) saving.wait();
        ticket.reset();
    }
    void Tick(UnityIl2CppBridge& il,const StageResourceVersion& version,const std::wstring& ui,
              uint64_t now,GakuLogService* log) {
        if(!version.revision || !version.database || !il.ready) return;
        try {
            if(database==version.database && revision==version.revision) {
                if (!probe.empty()) ProbeCached([&](auto& name,Source& hit){return Lookup(il,name,hit);});
                SaveIndex(now);
            }
            if(now<next) return;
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
                retryScan=0; finished=false; dirty=true; published.clear(); json="{}";
                indexReady=indexDirty=false;
                probe.clear(); diskHits.clear();
                if(!Plan(ui)) { database=revision=0; next=now+30000; return; }
                database=version.database; revision=version.revision;
                if(log && log->write) log->write(log->context,GAKU_LOG_INFO,
                    ("[GakuStage] Cover scan Rev "+std::to_string(revision)+" candidates="+std::to_string(resources.size())).c_str());
            }
            if(dirty) Schedule();
            for(int budget=0;budget<3 && !discovery.empty();++budget) {
                auto& item=discovery.front();
                Source hit;
                if(!Lookup(il,item.resource,hit)) break;
                if(!hit.digest.empty()) {
                    resources.emplace(item.key,item.resource);
                    extras.insert(item.key);
                    dirty=true;
                }
                discovery.pop_front();
            }
            if(discovery.empty() && !auditStarted) {
                auditStarted=true;
                BeginAudit();
            }
            if(pending.empty() || ticket) AuditStep([&](auto& name,Source& hit){return Lookup(il,name,hit);},log);
            for(int budget=0;budget<4 && !pending.empty();++budget) {
                auto& check=pending.front();
                if(!ticket) {
                    if(published.contains(check.key)) { pending.pop_front(); continue; }
                    source={};
                    if(!Lookup(il,check.resource,source)) { Complete(false,now,log); return; }
                    if(source.digest.empty()) {
                        unavailable.insert(check.key);
                        if(log && log->write) log->write(log->context,GAKU_LOG_WARNING,
                            ("[GakuStage] Cover unavailable: "+check.resource).c_str());
                        pending.pop_front(); continue;
                    }
                    if(Present(folder/("octo-"+source.digest+".png"))) {
                        Publish(check.key,source.digest);
                        pending.pop_front(); continue;
                    }
                    // Probe the rest of this page before starting a slow transfer.
                    if(!check.checked && pending.size()>1) {
                        check.checked=true;
                        pending.push_back(std::move(check));
                        pending.pop_front();
                        continue;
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
                    ("[GakuStage] Cover demand finished, cached="+std::to_string(published.size())+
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

#pragma once
#include <algorithm>
#include <cmath>
#include "../include/GkJsonLite.hpp"
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <string>

namespace GakuStage {
class ExternalPackages {
    std::filesystem::path directory, previousDirectory, legacyDirectory;
    GakuFileDialogService dialog{};
    uint64_t ticket = 0;
    std::string selection;
    mutable std::mutex selectionMutex;

    static std::string Utf8(const std::filesystem::path& name) {
        const auto s = name.u8string();
        return {s.begin(), s.end()};
    }

    static bool Supported(const std::filesystem::path& path,bool allowExample=false) {
        const auto ext = path.extension().wstring();
        if (_wcsicmp(ext.c_str(), L".bundle") && _wcsicmp(ext.c_str(), L".unity3d")) return false;
        const auto filename = path.filename().wstring();
        if ((!allowExample && !_wcsicmp(filename.c_str(), L"meni-shuki-rush-scene.bundle")) ||
            !_wcsicmp(filename.c_str(), L"meni-shuki-rush.bundle")) return false;
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        std::error_code error;
        if (std::filesystem::symlink_status(path, error).type() != std::filesystem::file_type::regular) return false;
        char header[8]{};
        std::ifstream stream(path, std::ios::binary);
        return stream.read(header, sizeof(header)) && std::memcmp(header, "UnityFS", sizeof(header)) == 0;
    }

public:
    static std::string JsonString(std::string_view value) {
        std::string json = "\"";
        for (unsigned char ch : value) {
            if (ch == '\\' || ch == '"') json += '\\';
            if (ch < 0x20) {
                constexpr char hex[] = "0123456789abcdef";
                json += "\\u00";
                json += hex[ch >> 4];
                json += hex[ch & 15];
            } else json += static_cast<char>(ch);
        }
        return json + '"';
    }

    void Init(const std::wstring& plugins, const GakuHostApi& host) {
        directory = std::filesystem::path(plugins) / L"GakuStage/ExternalStage";
        previousDirectory = std::filesystem::path(plugins) / L"GakuStage.ExternalStage";
        legacyDirectory = std::filesystem::path(plugins) / L"GakuMotion.ExternalStage";
        if (host.queryService) host.queryService(host.hostContext, GAKU_SERVICE_FILE_DIALOG,
            GAKU_SERVICE_VERSION, sizeof(dialog), &dialog);
    }

    inline static constexpr const char* categories[]{"Scenes","Motions","Cameras","Audio","Props","Lighting","Timelines","Lyrics","Covers","Sources","Extras"};
    static bool Directory(const std::filesystem::path& path) {
        auto attr = GetFileAttributesW(path.c_str());
        return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) && !(attr & FILE_ATTRIBUTE_REPARSE_POINT);
    }
    static bool SafePart(std::string_view s) {
        return !s.empty() && s.size() <= 768 && s.back() != '.' && s.back() != ' ' &&
            s.find_first_of(R"(\/:<>*?"|)") == s.npos && std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32;}) &&
            MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0)>0;
    }
    std::filesystem::path Root(std::string_view id) const {
        if(id=="meni-shuki-rush-scene.bundle") id="meni-shuki-rush";
        else id=id.substr(0,id.find('/'));
        if(!SafePart(id) || !Directory(directory)) return {};
        auto root=directory/std::u8string(id.begin(),id.end());
        return Directory(root) ? root : std::filesystem::path{};
    }
    std::filesystem::path Asset(std::string_view id,std::string_view relative) const {
        auto root=Root(id);
        if(root.empty() || relative.size()>1024) return {};
        for(;;) {
            auto slash=relative.find('/');
            auto part=relative.substr(0,slash);
            if(!SafePart(part)) return {};
            root/=std::u8string(part.begin(),part.end());
            if(slash==relative.npos) break;
            if(!Directory(root)) return {};
            relative.remove_prefix(slash+1);
        }
        std::error_code ec;
        if((GetFileAttributesW(root.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) || !std::filesystem::is_regular_file(root,ec)) return {};
        return root;
    }
private:
    static constexpr auto exampleFile = "meni-shuki-rush-scene.bundle";
    static constexpr auto exampleScene = "Scenes/meni-shuki-rush-scene.bundle";

    bool HasExampleScene() const {
        // Match ResolveBundleFullPath. A stale prefab alone is not a scene.
        auto scene=Asset(exampleFile,exampleScene);
        if(!scene.empty()) return Supported(scene,true);
        const auto plugins=directory.parent_path().parent_path();
        for(const auto& root:{plugins/L"GakuStage/Assets",plugins/L"GakuStage.Assets",
                              directory,previousDirectory,legacyDirectory}) {
            if(!Directory(root)) continue;
            const auto file=root/exampleFile;
            std::error_code ec;
            if(std::filesystem::is_regular_file(file,ec)) return Supported(file,true);
        }
        return false;
    }

    // File inventory only. Opening the actual scene, clips and director stays with the player.
    const char* CheckTracks(const std::string& id,const GakuMotion::jsonlite::Value& perf,
                            std::string& missing) const {
        auto available=[&](const std::string& path) {
            auto file=Asset(id,path);
            std::error_code ec;
            if(!file.empty() && std::filesystem::file_size(file,ec)>0 && !ec) return true;
            missing=path;
            return false;
        };
        const auto profile=perf.StringPath("nativeProfile","");
        if(!profile.empty()) {
            if(!profile.starts_with("Timelines/") || !profile.ends_with(".performance.json")) return "invalid";
            if(!available(profile)) return "missingTracks";
            GakuMotion::jsonlite::Value data;
            std::string error;
            if(!GakuMotion::jsonlite::ParseFile(Utf8(Asset(id,profile)),data,error) ||
               data.IntPath("version",0)!=1) return "invalid";
            auto timeline=data.StringPath("timeline",""), audio=data.StringPath("audio","");
            auto duration=data.FloatPath("durationSeconds",0);
            if(!timeline.ends_with(".bundle") || (!audio.empty() && !audio.ends_with(".wav")) ||
               !(duration>0 && duration<=3600)) return "invalid";
            return available("Timelines/"+timeline) && (audio.empty() || available("Audio/"+audio))
                ? "ready" : "missingTracks";
        }
        auto duration=perf.FloatPath("durationSeconds",0);
        if(!std::isfinite(duration) || duration<0 || duration>86400) return "invalid";
        bool playable=perf.BoolPath("embeddedTimeline",false) || duration>0;
        auto check=[&](const std::string& key,const char* folder,const char* suffix) -> const char* {
            const auto path=perf.StringPath(key,"");
            if(path.empty()) return nullptr;
            if(!path.starts_with(folder) || !path.ends_with(suffix)) return "invalid";
            playable=true;
            return available(path)?nullptr:"missingTracks";
        };
        for(int i=0;i<10;++i)
            if(auto issue=check("motion"+std::to_string(i),"Motions/",".gkclip")) return issue;
        if(auto issue=check("camera","Cameras/",".gkcamera")) return issue;
        if(auto issue=check("audio","Audio/",".wav")) return issue;
        return playable?"ready":"scene";
    }

public:
    std::string Snapshot() const {
        const bool meniScene=HasExampleScene();
        std::set<std::string> files;
        for (const auto& root : {directory, previousDirectory, legacyDirectory}) {
            std::error_code error;
            for (std::filesystem::directory_iterator it(root, error), end; !error && it != end; it.increment(error)) {
                if (Supported(it->path())) files.insert(Utf8(it->path().filename()));
            }
        }
        std::string library="[";
        std::error_code ec;
        if(Directory(directory)) for(std::filesystem::directory_iterator it(directory,ec),end;!ec && it!=end;it.increment(ec)){
            auto path=it->path();
            auto id=Utf8(path.filename());
            if(!Directory(path) || !SafePart(id)) continue;
            if(library.size()>1) library+=',';
            GakuMotion::jsonlite::Value cfg;
            std::string error;
            auto manifest=Asset(id,"stage.json");
            const bool parsed=!manifest.empty() && GakuMotion::jsonlite::ParseFile(Utf8(manifest),cfg,error);
            const auto scene=cfg.StringPath("scene","");
            const auto* perf=cfg.Find("performance");
            const bool playable=cfg.IntPath("version",0)==1 && perf && perf->IsObject();
            std::string missing;
            const char* availability="scene";
            if(!manifest.empty()) {
                if(!parsed || cfg.IntPath("version",0)!=1 || !scene.starts_with("Scenes/") ||
                   !SafePart(scene.substr(7))) availability="invalid";
                else if((id=="meni-shuki-rush" && scene==exampleScene) ? !meniScene : Resolve(id+"/"+scene).empty()) {
                    availability="missingScene";
                    missing=scene;
                } else if(playable) availability=CheckTracks(id,*perf,missing);
                else if(perf) availability="invalid";
            }
            library+="{\"id\":"+JsonString(id)+",\"name\":"+JsonString(cfg.StringPath("name",id))+
                ",\"scene\":"+JsonString(scene)+",\"availability\":"+JsonString(availability)+
                ",\"missing\":"+JsonString(missing)+
                ",\"performance\":"+JsonString(playable?scene:"")+",\"files\":[";
            bool first=true;
            std::error_code err;
            for(std::filesystem::recursive_directory_iterator f(path,err),last;!err && f!=last;f.increment(err)) {
                if((GetFileAttributesW(f->path().c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) || f.depth()>8) {
                    f.disable_recursion_pending(); continue;
                }
                if(!f->is_regular_file(err)) continue;
                auto rel=Utf8(f->path().lexically_relative(path));
                std::replace(rel.begin(),rel.end(),'\\','/');
                if(rel.starts_with("Scenes/") && f.depth()==1 && Supported(f->path(),id!="meni-shuki-rush")) files.insert(id+"/"+rel);
                if(!first) library+=',';
                first=false;
                library+=JsonString(rel);
            }
            library+="]}";
        }
        std::string response;
        {
            std::lock_guard lock(selectionMutex);
            response = "{\"library\":"+library+"],\"meniScene\":" + (meniScene?"true":"false") +
                ",\"selection\":" + JsonString(selection) + ",\"packages\":[";
        }
        bool first = true;
        for (const auto& file : files) {
            if (!first) response += ',';
            first = false;
            response += JsonString(file);
        }
        return response + "]}";
    }

    std::string Resolve(std::string_view name) const {
        auto split=name.find("/Scenes/");
        if(split!=name.npos) {
            if(!SafePart(name.substr(0,split)) || !SafePart(name.substr(split+8))) return {};
            auto file=Asset(name,name.substr(split+1));
            return !file.empty() && Supported(file,true) ? Utf8(file) : "";
        }
        if (name.empty() || name.size() > 4 * 255 || name.find_first_of(R"(\/:<>*?"|)") != name.npos ||
            std::any_of(name.begin(), name.end(), [](unsigned char ch) { return ch < 32; })) return {};
        wchar_t filename[256]{};
        if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), static_cast<int>(name.size()),
                filename, static_cast<int>(std::size(filename) - 1))) return {};
        for (const auto& root : {directory, previousDirectory, legacyDirectory}) {
            const auto path = root / filename;
            if (Supported(path)) return Utf8(path);
        }
        return {};
    }

    bool Select(const std::string& name) {
        if (!name.empty() && Resolve(name).empty()) return false;
        std::lock_guard lock(selectionMutex);
        selection = name;
        return true;
    }

    bool OpenFolder(const std::string& id={}) const {
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        auto folder=id.empty()?directory:Root(id);
        return !error && !folder.empty() && reinterpret_cast<INT_PTR>(
            ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
    }

    std::string ImportFolder(const std::filesystem::path& folder){
        const auto id=Utf8(folder.filename());
        const auto fail=R"({"state":"failed","message":"请检查演出目录、stage.json 和场景文件。目录内不能有链接或同名包。"})";
        if(!SafePart(id) || !Directory(folder) || (GetFileAttributesW((folder/"stage.json").c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)) return fail;
        GakuMotion::jsonlite::Value cfg;
        std::string error;
        if(!GakuMotion::jsonlite::ParseFile(Utf8(folder/"stage.json"),cfg,error) || cfg.IntPath("version",0)!=1) return fail;
        auto scene=cfg.StringPath("scene","");
        if(!scene.starts_with("Scenes/") || !SafePart(scene.substr(7)) || !Directory(folder/"Scenes")) return fail;
        auto file=folder/std::u8string(scene.begin(),scene.end());
        if(!Supported(file,true)) return fail;
        std::error_code ec;
        std::filesystem::create_directories(directory,ec);
        if(ec || !Directory(directory)) return fail;
        auto target=directory/folder.filename();
        if(std::filesystem::equivalent(folder,target,ec)) return R"({"state":"accepted"})";
        ec.clear();
        if(std::filesystem::exists(target,ec) || ec) return fail;
        std::vector<std::filesystem::path> files;
        for(std::filesystem::recursive_directory_iterator f(folder,ec),end; !ec && f!=end; f.increment(ec)){
            auto path=f->path();
            if((GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) || f.depth()>8 ||
                std::filesystem::equivalent(path,directory,ec) || ec) return fail;
            if(f->is_regular_file(ec)) files.push_back(path.lexically_relative(folder));
        }
        if(ec) return fail;
        auto temporary=directory.parent_path()/(L".stage-import-"+std::to_wstring(GetTickCount64()));
        if(!std::filesystem::create_directory(temporary,ec)) return fail;
        for(auto category:categories){
            std::filesystem::create_directory(temporary/category,ec);
            if(ec) return fail;
        }
        for(auto& rel:files){
            std::filesystem::create_directories((temporary/rel).parent_path(),ec);
            if(ec || !std::filesystem::copy_file(folder/rel,temporary/rel,ec)) return fail;
        }
        if(!MoveFileW(temporary.c_str(),target.c_str())) return fail;
        return R"({"state":"accepted"})";
    }

    bool BeginImport() {
        if (ticket || !dialog.beginOpen || !dialog.poll || !dialog.release) return false;
        const GakuFileFilter filter{L"整套演出清单或 Unity 场景", L"stage.json;*.bundle;*.unity3d"};
        const GakuFileDialogRequest request{GAKU_SERVICE_VERSION, sizeof(request), L"选择解包目录中的 stage.json 或单独的场景包", 1, &filter};
        return dialog.beginOpen(dialog.context, &request, &ticket) == GAKU_OK && ticket != 0;
    }

    void CloseDialog() {
        if (ticket && dialog.release) dialog.release(dialog.context, ticket);
        ticket = 0;
    }

    std::string PollImport() {
        if (!ticket) return "{\"state\":\"cancelled\"}";
        GakuFileDialogResult info{};
        auto status = dialog.poll(dialog.context, ticket, sizeof(info), &info, 0, nullptr);
        if (status == GAKU_OK && info.state == GAKU_FILE_DIALOG_PENDING) return "{\"state\":\"pending\"}";
        std::string selected;
        if (status == GAKU_OK && info.state == GAKU_FILE_DIALOG_ACCEPTED && info.requiredBytes > 1 &&
            info.requiredBytes <= 131072) {
            selected.resize(info.requiredBytes);
            status = dialog.poll(dialog.context, ticket, sizeof(info), &info,
                static_cast<uint32_t>(selected.size()), selected.data());
            if (status == GAKU_OK) selected.resize(std::strlen(selected.c_str()));
            else selected.clear();
        }
        CloseDialog();
        if (status == GAKU_OK && info.state == GAKU_FILE_DIALOG_CANCELLED) return "{\"state\":\"cancelled\"}";
        const auto source = std::filesystem::path(std::u8string(selected.begin(), selected.end()));
        if(!_wcsicmp(source.filename().c_str(),L"stage.json")) return ImportFolder(source.parent_path());
        if (!_wcsicmp(source.filename().c_str(), L"meni-shuki-rush.bundle"))
            return "{\"state\":\"failed\",\"message\":\"这是旧版 Meni 预制体包，请使用列表中的 Meni 舞台。\"}";
        if (!_wcsicmp(source.filename().c_str(), L"meni-shuki-rush-scene.bundle"))
            return HasExampleScene()
                ? R"({"state":"failed","message":"Meni 场景已在外部舞台列表中。"})"
                : R"({"state":"failed","message":"请选择 Meni 演出包的 stage.json，或将独立场景复制到外部舞台根目录后刷新。"})";
        if (!Supported(source)) return "{\"state\":\"failed\",\"message\":\"请选择有效的 UnityFS 舞台包。\"}";
        auto id=Utf8(source.stem());
        if(!SafePart(id) || !_wcsicmp(source.stem().c_str(), L"meni-shuki-rush")) return R"({"state":"failed","message":"请更换场景文件名。"})";
        auto root=directory/source.stem();
        const auto destination = root / "Scenes" / source.filename();
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        if (error) return "{\"state\":\"failed\",\"message\":\"无法创建舞台包目录。\"}";
        if(Directory(directory)) std::filesystem::create_directory(root,error);
        if(error || !Directory(directory) || !Directory(root)) return R"({"state":"failed","message":"无法创建舞台目录。"})";
        for(auto category:categories) {
            std::filesystem::create_directory(root/category,error);
            if(error || !Directory(root/category)) return R"({"state":"failed","message":"无法建立分类目录。"})";
        }
        wchar_t temp[MAX_PATH]{};
        if (!GetTempFileNameW(destination.parent_path().c_str(), L"gks", 0, temp)) {
            return "{\"state\":\"failed\",\"message\":\"无法创建舞台导入文件。\"}";
        }
        if (!CopyFileW(source.c_str(), temp, FALSE) || !MoveFileW(temp, destination.c_str())) {
            const DWORD failure = GetLastError();
            DeleteFileW(temp);
            return failure == ERROR_ALREADY_EXISTS || failure == ERROR_FILE_EXISTS
                ? "{\"state\":\"failed\",\"message\":\"同名舞台包已存在，可从列表选择。\"}"
                : "{\"state\":\"failed\",\"message\":\"无法复制舞台包。\"}";
        }
        {
            std::lock_guard lock(selectionMutex);
            selection = id+"/Scenes/"+Utf8(destination.filename());
        }
        return "{\"state\":\"accepted\"}";
    }
};
}

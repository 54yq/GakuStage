#pragma once
#include "StagePaths.hpp"
#include <shobjidl.h>
#include <shlobj.h>
#include <wrl/client.h>
#include <future>
#include <fstream>
#pragma comment(lib,"uuid.lib")

namespace GakuStage {
class StageCaptureDirectory {
    using Path=std::filesystem::path;
    std::future<Path> picker;
    std::atomic<DWORD> thread{};
    std::atomic<bool> closing{};
    static Path Config(const Path& plugins,bool movie){
        return StageConfigDirectory(plugins)/(movie?L"MovieDirectory.txt":L"PhotoDirectory.txt");
    }
    Path Choose(const Path& initial,bool movie){
        if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))throw std::runtime_error("STA");
        struct Cleanup{~Cleanup(){CoUninitialize();}} cleanup;
        Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
        if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog))) ||
           FAILED(dialog->SetOptions(FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT)))
            throw std::runtime_error("dialog");
        dialog->SetTitle(movie?L"设置录像保存目录":L"设置照片保存目录");
        Microsoft::WRL::ComPtr<IShellItem> item;
        if(SUCCEEDED(SHCreateItemFromParsingName(initial.c_str(),nullptr,IID_PPV_ARGS(&item))))dialog->SetFolder(item.Get());
        thread=GetCurrentThreadId();
        if(closing)return {};
        const auto hr=dialog->Show(nullptr);
        thread=0;
        if(hr==HRESULT_FROM_WIN32(ERROR_CANCELLED))return {};
        item.Reset();
        PWSTR text{};
        if(FAILED(hr) || FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&text)))
            throw std::runtime_error("path");
        Path chosen(text);
        CoTaskMemFree(text);
        return chosen;
    }
public:
    static Path Get(const Path& plugins,bool movie){
        std::ifstream f(Config(plugins,movie),std::ios::binary);
        std::string line;
        if(std::getline(f,line)){
            auto path=Path(std::u8string(line.begin(),line.end()));
            if(path.is_absolute())return path;
        }
        return plugins.parent_path()/L"Captures/GakuStage";
    }
    static bool Save(const Path& plugins,bool movie,const Path& target){
        if(!target.is_absolute() || !std::filesystem::is_directory(target))return false;
        auto file=Config(plugins,movie),tmp=file;
        tmp+=L".tmp";
        std::filesystem::create_directories(file.parent_path());
        std::ofstream f(tmp,std::ios::binary|std::ios::trunc);
        auto bytes=target.u8string();
        f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
        f.close();
        return f && MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    }
    const char* Request(const Path& plugins,bool movie,const std::string& op,std::string& result)try{
        if(plugins.empty())return "插件目录尚未就绪。";
        if(op=="choose" && !picker.valid()){
            closing=false;
            picker=std::async(std::launch::async,[this,movie,plugins]{
                auto path=Choose(Get(plugins,movie),movie);
                if(!path.empty() && !Save(plugins,movie,path))throw std::runtime_error("save");
                return path;
            });
        }
        if(op=="open"){
            auto path=Get(plugins,movie);
            std::filesystem::create_directories(path);
            if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
                return "无法打开保存目录。";
        }
        if(picker.valid() && op!="open"){
            if(picker.wait_for(std::chrono::seconds(0))!=std::future_status::ready){
                result=R"({"pending":true})";return nullptr;
            }
            auto path=picker.get();
            if(path.empty()){result=R"({"cancelled":true})";return nullptr;}
            auto bytes=path.u8string();
            result=R"({"directory":)"+ExternalPackages::JsonString(std::string(bytes.begin(),bytes.end()))+"}";
        }else result="{}";
        return nullptr;
    }catch(...){return "无法访问或设置保存目录，请检查目录权限。";}
    void Close(){
        closing=true;
        while(picker.valid() && picker.wait_for(std::chrono::milliseconds(50))!=std::future_status::ready){
            if(auto id=thread.load())EnumThreadWindows(id,[](HWND w,LPARAM)->BOOL{
                if(IsWindowVisible(w))PostMessageW(w,WM_CLOSE,0,0);
                return TRUE;
            },0);
        }
        if(picker.valid())try{picker.get();}catch(...){}
    }
};
}

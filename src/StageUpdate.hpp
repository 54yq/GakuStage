#pragma once
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>
#include "../include/GkJsonLite.hpp"

namespace GakuStage {

// Only the packaged worker chooses the repository, URL, and installation paths.
class StageUpdate {
    HANDLE process{};
    std::filesystem::path report;
    std::string last = R"({"phase":"idle"})";
    static constexpr auto failed = R"({"phase":"failed","message":"无法准备更新，请检查安装目录或手动下载。"})";

    static std::wstring Wide(const std::string& s) { return {s.begin(), s.end()}; }

public:
    ~StageUpdate() { if (process) CloseHandle(process); }

    static bool Tag(const std::string& tag) {
        if (tag.size()<6 || tag.size()>21 || tag[0]!='v') return false;
        int fields=0, digits=0;
        for (size_t i=1;i<tag.size();++i) {
            if (tag[i]=='.' && digits) { ++fields; digits=0; }
            else if (tag[i]<'0' || tag[i]>'9' || ++digits>6) return false;
        }
        return fields==2 && digits;
    }

    const std::string& Status() {
        if (!process) return last;
        const bool done=WaitForSingleObject(process,0)==WAIT_OBJECT_0;
        if (std::ifstream in(report,std::ios::binary|std::ios::ate); in && in.tellg()>0 && in.tellg()<8192) {
            std::string text(size_t(in.tellg()),'\0'), error;
            in.seekg(0);
            GakuMotion::jsonlite::Value value;
            if (in.read(text.data(),text.size()) && GakuMotion::jsonlite::ParseText(text,value,error) && value.IsObject())
                last=std::move(text);
        }
        if (done) {
            CloseHandle(process);
            process=nullptr;
            GakuMotion::jsonlite::Value value;
            std::string error;
            if (!GakuMotion::jsonlite::ParseText(last,value,error) ||
                (value.StringPath("phase","")!="ready" && value.StringPath("phase","")!="failed"))
                last=failed;
            DeleteFileW(report.c_str());
        }
        return last;
    }

    const char* Begin(const std::filesystem::path& plugins, const std::string& current,
                      const std::string& tag, const std::string& digest) {
        if (!Tag(tag) || digest.size()!=64 || digest.find_first_not_of("0123456789abcdef")!=digest.npos)
            return "版本号或附件摘要无效。";
        Status();
        if (process) return "更新正在准备中。";
        auto dir=plugins/L"GakuStage/Prepare";
        auto exe=dir/L"python.exe";
        std::error_code ec;
        if (!std::filesystem::is_regular_file(dir/L"stage_update.py",ec))
            return "缺少更新组件，请手动安装完整精简包。";
        const auto token=std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
        report=plugins.parent_path()/L"Temp"/(L"gakustage-update-"+token+L".json");
        auto command=L"\""+exe.wstring()+L"\" -I -B -X utf8 stage_update.py "+
                     Wide(current)+L" "+Wide(tag)+L" "+Wide(digest)+L" "+token;
        STARTUPINFOW si{};
        si.cb=sizeof(si);
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                            nullptr,dir.c_str(),&si,&pi)) return "无法启动更新组件，请手动安装。";
        CloseHandle(pi.hThread);
        process=pi.hProcess;
        last=R"({"phase":"checking","message":"正在检查安装环境"})";
        return nullptr;
    }
};
}

#include "../include/VideoExporter/FfmpegPipeline.hpp"
#include "../src/StagePaths.hpp"
#include <cassert>
#include <fstream>
int main(){
    using namespace GakuStage;
    namespace fs = std::filesystem;
    auto root = fs::temp_directory_path() / (L"测试 plugins " + std::to_wstring(GetCurrentProcessId()));
    auto exe = root / L"GakuStage/Tools/FFmpeg/ffmpeg.exe";
    assert(StageFfmpegPath(root,"").empty());
    fs::create_directories(exe.parent_path());
    std::ofstream(exe).put('x');
    assert(StageFfmpegPath(root,"custom")=="custom");
    SetEnvironmentVariableW(L"PATH", L"");
    std::wstring found,probe;
    std::string error;
    bool ok=VideoExporter::FfmpegPipeline::ResolveExecutables(StageFfmpegPath(root,""),found,probe,error);
    assert(ok && fs::equivalent(found,exe));
    fs::remove(exe);
    for(auto p=exe.parent_path();p!=root.parent_path();p=p.parent_path()) fs::remove(p);
    puts("PASS bundled, manual, missing, empty PATH");
}

// Pure argument and policy checks. No devices, processes, probes or encoders.
#include "../include/VideoExporter/FfmpegPipeline.hpp"
#include "../include/GkJsonLite.hpp"
#include "../src/StageMovieSettings.hpp"
#include <cassert>
#include <cstdio>
using namespace GakuStage;
using VideoExporter::FfmpegPipeline;
int main(){
    const std::vector<std::string> order{"h264_nvenc","hevc_nvenc","h264_amf","hevc_amf",
        "h264_qsv","hevc_qsv","libx264","libx265"};
    auto parse=[](const char* json){
        GakuMotion::jsonlite::Value args;std::string error;MovieSettings s;
        assert(GakuMotion::jsonlite::ParseText(json,args,error));
        return !s.Parse(args);
    };
    assert(parse(R"({"bitrateMbps":11})"));
    assert(parse(R"({"rateControl":"vbr","bitrateMbps":60,"peakMbps":100})"));
    assert(!parse(R"({"rateControl":"vbr","bitrateMbps":60,"peakMbps":50})"));
    assert(parse(R"({"rateControl":"cq","customCq":11})"));
    assert(!parse(R"({"rateControl":"cq","customCq":52})"));
    assert(!parse(R"({"rateControl":"cq","customCq":11,"bitrateMbps":60})"));
    assert(!parse(R"({"nvencP7":true,"encoder":"hevc_nvenc"})"));
    assert(!parse(R"({"nvencP7":true,"offline":true,"encoder":"h264_nvenc"})"));
    assert(parse(R"({"nvencP7":true,"offline":true,"encoder":"hevc_nvenc","rateControl":"vbr","bitrateMbps":80,"peakMbps":120})"));
    assert(!parse(R"({"lightSharpen":true})"));
    assert(!parse(R"({"lightSharpen":true,"nvencP7":true,"offline":true,"encoder":"hevc_nvenc","rateControl":"vbr","bitrateMbps":80,"peakMbps":120,"clean":true,"size":"2160","fps":60})"));
    assert(parse(R"({"lightSharpen":true,"nvencP7":true,"offline":true,"encoder":"hevc_nvenc","rateControl":"vbr","bitrateMbps":80,"peakMbps":120,"clean":true,"size":"2160","fps":120})"));
    assert(parse(R"({"lightSharpen":true,"nvencP7":true,"offline":true,"encoder":"hevc_nvenc","rateControl":"vbr","bitrateMbps":60,"peakMbps":90,"clean":true,"size":"2160","fps":120})"));
    assert(!parse(R"({"lightSharpen":true,"nvencP7":true,"offline":true,"encoder":"hevc_nvenc","rateControl":"vbr","bitrateMbps":60,"peakMbps":120,"clean":true,"size":"2160","fps":120})"));
    assert(!parse(R"({"lightSharpen":true,"nvencP7":true,"offline":true,"encoder":"hevc_nvenc","rateControl":"vbr","bitrateMbps":80,"peakMbps":90,"clean":true,"size":"2160","fps":120})"));
    MovieSettings settings;
    const std::wstring tags[]={L"H264-NVENC",L"HEVC-NVENC",L"H264-AMF",L"HEVC-AMF",L"H264-QSV",L"HEVC-QSV",L"H264-x264",L"HEVC-x265"};
    for(size_t i=0;i<order.size();++i){
        MovieSettings autoMode;
        auto resolved=autoMode.SelectPipeCodec([&](const char* name){return order[i]==name;});
        for(bool clean:{true,false})for(auto ext:{"mp4","mkv","mov"}){
            autoMode.clean=clean;autoMode.format=ext;
            assert(autoMode.OutputName(L"Stage-120fps",resolved)==
                std::wstring(clean?L"Stage-120fps-clean-":L"Stage-120fps-game-")+tags[i]+autoMode.Ext());
        }
    }
    assert(settings.DirectCandidate());
    std::vector<std::string> calls;
    assert(settings.SelectPipeCodec([&](const char* name){calls.emplace_back(name);return false;}).empty());
    assert(calls==order);
    for(auto& codec:order){
        settings.encoder="auto";
        auto selected=settings.SelectPipeCodec([&](const char* name){return name==codec;});
        assert(selected==codec);
        for(auto ext:{"mp4","mkv","mov"}){
            settings.encoder=codec;settings.format=ext;
            assert(settings.Compatible());
            assert(settings.DirectCandidate()==codec.ends_with("_nvenc"));
            assert(FfmpegPipeline::ResolveEffectiveCodec(codec,{})==codec);
            calls.clear();
            assert(settings.SelectPipeCodec([&](const char* name){calls.emplace_back(name);return false;}).empty());
            assert(calls.size()==1 && calls.front()==codec);
            for(bool offline:{false,true})for(unsigned rate:{0u,20u}){
                std::vector<std::wstring> args;
                FfmpegPipeline::AppendVideoEncoderArgs(args,codec,"yuv420p",18,rate,offline);
                auto arg=[&](const wchar_t* key){
                    auto it=std::find(args.begin(),args.end(),key);
                    return it==args.end()?std::wstring{}:*std::next(it);
                };
                assert(arg(L"-c:v")==std::wstring(codec.begin(),codec.end()));
                const bool enhanced=offline && codec.ends_with("_nvenc");
                assert(arg(L"-rc-lookahead")== (enhanced?L"16":L""));
                assert(arg(L"-multipass")== (enhanced?L"fullres":L""));
                const bool nv12=codec.ends_with("_amf") || codec.ends_with("_qsv");
                assert(arg(L"-pix_fmt")== (nv12?L"nv12":L"yuv420p"));
                if(rate)assert(arg(L"-b:v")==L"20M");
                else assert(arg(codec.ends_with("_amf")?L"-qp_i":codec.ends_with("_qsv")?L"-global_quality":
                    codec.ends_with("_nvenc")?L"-cq":L"-crf")==L"18");
                args.clear();
                FfmpegPipeline::AppendVideoEncoderArgs(args,codec,"yuv420p",18,60,offline,100);
                assert(arg(L"-b:v")==L"60M" && arg(L"-maxrate")==L"100M");
                if(codec.ends_with("_nvenc")){
                    assert(arg(L"-rc")==L"vbr");
                    if(offline && codec=="hevc_nvenc"){
                        args.clear();
                        FfmpegPipeline::AppendVideoEncoderArgs(args,codec,"yuv420p",14,80,true,120,true);
                        assert(arg(L"-preset")==L"p7" && arg(L"-rc-lookahead")==L"31");
                        assert(arg(L"-b:v")==L"80M" && arg(L"-maxrate")==L"120M" && arg(L"-multipass")==L"fullres");
                    }
                    for(int cq:{1,11,31,51}){
                        args.clear();
                        FfmpegPipeline::AppendVideoEncoderArgs(args,codec,"yuv420p",cq,0,offline);
                        assert(arg(L"-cq")==std::to_wstring(cq));
                    }
                }
            }
        }
    }
    settings.encoder="not_an_encoder";assert(!settings.Compatible());
    puts("PASS 8 codecs, 3 containers, quality/bitrate, auto fallback, strict manual selection");
}

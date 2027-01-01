#pragma once
namespace GakuStage {
struct MovieSettings {
    std::string format="mp4", encoder="auto", size="fit1080";
    std::string audioCodec="aac";
    bool nvencP7=false,lightSharpen=false;
    bool bars=false,lyrics=false;
    bool Overlay()const{return clean && (bars || lyrics);}
    bool fast=false,offline=false,clean=false,range=false,window=true;
    float inPoint{},outPoint{};
    unsigned width{},height{};
    // Zero preserves the existing constant quality encoder configuration.
    unsigned bitrateMbps{},audioKbps{256},peakMbps{},customCq{};
    std::string rateControl="quality";
    int Quality(std::string_view codec)const{
        return customCq?int(customCq):(codec=="hevc_nvenc"?14:18);
    }
    bool ExplicitNvenc()const{return rateControl=="cq";}
    static bool Rate(unsigned fps) {
        for(auto n:{24,25,30,48,50,60,90,120}) if(n==fps)return true;
        return false;
    }
    inline static constexpr const char* encoders[]{
        "h264_nvenc","hevc_nvenc","h264_amf","hevc_amf",
        "h264_qsv","hevc_qsv","libx264","libx265"
    };
    bool DirectCandidate()const{
        return encoder=="auto" || encoder=="h264_nvenc" || encoder=="hevc_nvenc";
    }
    template<class Check> std::string SelectPipeCodec(Check check)const{
        for(auto name:encoders)
            if((encoder=="auto" || encoder==name) && (!ExplicitNvenc() || std::string_view(name).ends_with("_nvenc")) && check(name))return name;
        return {};
    }
    bool Compatible() const {
        return (audioCodec=="aac" || (audioCodec=="alac" && format=="mp4")) &&
            (format=="mp4" || format=="mkv" || format=="mov") &&
            (encoder=="auto" || std::find(std::begin(encoders),std::end(encoders),encoder)!=std::end(encoders));
    }
    const char* Parse(const GakuMotion::jsonlite::Value& args){
        format=args.StringPath("format","mp4");
        audioCodec=args.StringPath("audioCodec","aac");
        if(audioCodec!="aac" && audioCodec!="alac")return "音频编码仅支持 AAC 或 ALAC。";
        if(audioCodec=="alac" && format!="mp4")return "使用 ALAC 无损音频请选择 MP4。";
        encoder=args.StringPath("encoder","auto");
        nvencP7=args.BoolPath("nvencP7",false);
        if(nvencP7 && (encoder!="hevc_nvenc" || !args.BoolPath("offline",false)))return "P7 仅用于 HEVC NVENC 离线导出。";
        size=args.StringPath("size","fit1080");
        auto video=args.FloatPath("bitrateMbps",0);
        auto sound=args.FloatPath("audioKbps",256);
        if(!std::isfinite(video) || video<0 || video>200 || std::floor(video)!=video)
            return "视频码率须为 1 至 200 Mbps 的整数，或使用画质优先。";
        if(sound!=128 && sound!=192 && sound!=256 && sound!=320)
            return "音频码率须为 128、192、256 或 320 kbps。";
        bitrateMbps=static_cast<unsigned>(video);audioKbps=static_cast<unsigned>(sound);
        rateControl=args.StringPath("rateControl",bitrateMbps?"target":"quality");
        if(rateControl=="cbr")rateControl="target";
        if(!ExplicitNvenc() && rateControl!="vbr" && rateControl!="target" && rateControl!="quality")return "未知码率模式。";
        if(ExplicitNvenc() && !DirectCandidate())return "自定义 CQ 需使用 NVIDIA NVENC。";
        if((rateControl=="quality" || rateControl=="cq") != (bitrateMbps==0))return "请检查码率模式与视频码率。";
        auto peak=args.FloatPath("peakMbps",0),cq=args.FloatPath("customCq",0);
        if(!std::isfinite(peak) || std::floor(peak)!=peak ||
           (rateControl=="vbr" ? (peak<=video || peak>200) : peak!=0))return "VBR 峰值须为高于平均码率且不超过 200 的整数。";
        if(!std::isfinite(cq) || std::floor(cq)!=cq ||
           (rateControl=="cq" ? (cq<1 || cq>51) : cq!=0))return "CQ 须为 1 至 51 的整数。";
        peakMbps=unsigned(peak);customCq=unsigned(cq);
        clean=args.BoolPath("clean",false);
        lightSharpen=args.BoolPath("lightSharpen",false);
        const bool lightRate=(bitrateMbps==80 && peakMbps==120) || (bitrateMbps==60 && peakMbps==90);
        if(lightSharpen && (!nvencP7 || !clean || size!="2160" || args.IntPath("fps",0)!=120 ||
           rateControl!="vbr" || !lightRate || args.BoolPath("fast",false)))
            return "轻锐化仅用于 B站 4K120 的 60/90 或 80/120 Mbps 增强预设。";
        bars=clean && args.BoolPath("bars",false);
        lyrics=clean && args.BoolPath("lyrics",false);
        window=!clean && !args.BoolPath("legacyPresent",false);
        range=args.BoolPath("range",false);
        if(range){
            inPoint=args.FloatPath("inPoint",-1);outPoint=args.FloatPath("outPoint",-1);
            if(!std::isfinite(inPoint) || !std::isfinite(outPoint) || inPoint<0 || outPoint<=inPoint)
                return "请设置有效的入点和出点。";
        }
        if(!Compatible())return "请选择支持的视频编码器和 MP4、MKV 或 MOV 格式。";
        if(size=="custom"){
            width=args.IntPath("width",0);height=args.IntPath("height",0);
            if(width<64 || height<64 || width>4096 || height>4096 ||
               (width|height)&1 || uint64_t(width)*height>4096ULL*2160)
                return "宽高须为 64 至 4096 的偶数，总像素不超过 4096 × 2160。";
        }else if(size!="source" && size!="fit1080" && size!="720" && size!="1080" &&
                 size!="1440" && size!="1602" && size!="2160")return "请选择有效的输出尺寸。";
        return nullptr;
    }
    std::wstring OutputName(std::wstring stem,std::string_view actual)const{
        stem+=clean?L"-clean-":L"-game-";
        stem+=(actual.starts_with("hevc_") || actual=="libx265")?L"HEVC-":L"H264-";
        if(actual.ends_with("_nvenc"))stem+=L"NVENC";
        else if(actual.ends_with("_amf"))stem+=L"AMF";
        else if(actual.ends_with("_qsv"))stem+=L"QSV";
        else stem+=actual=="libx265"?L"x265":L"x264";
        return stem+Ext();
    }
    std::wstring Ext()const{return L"."+std::wstring(format.begin(),format.end());}
    void Dimensions(unsigned w,unsigned h,unsigned& x,unsigned& y)const {
        if(size=="custom"){x=width;y=height;return;}
        if(size=="source"){x=(w+1)&~1u;y=(h+1)&~1u;return;}
        if(size=="fit1080"){
            auto scale=std::min({1.,1920./std::max(w,h),1080./std::min(w,h)});
            x=std::max(2u,unsigned(w*scale/2+.5)*2);y=std::max(2u,unsigned(h*scale/2+.5)*2);
            return;
        }
        y=size=="720"?720:size=="1080"?1080:size=="1440"?1440:size=="1602"?1602:2160;
        x=y*16/9;if(h>w)std::swap(x,y);
    }
    void AddAudio(std::vector<std::wstring>& args) const {
        if(audioCodec=="alac"){
            // FFmpeg ALAC stores s32p input as 24-bit samples.
            args.insert(args.end(),{L"-c:a",L"alac",L"-ar",L"48000",L"-sample_fmt",L"s32p",L"-bits_per_raw_sample:a",L"24"});
            return;
        }
        args.insert(args.end(),{L"-c:a",L"aac",L"-b:a",std::to_wstring(audioKbps)+L"k"});
    }
};
}

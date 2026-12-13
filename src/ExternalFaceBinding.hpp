#pragma once
#include "ExternalTracks.hpp"
#include <array>

namespace GakuStage::external {
// Variant order follows GakuMotion GkFacialAdapterModel.hpp (see include/GakuMotion-LICENSE.txt).
struct FaceBinding {
    struct Variant { const char* name; std::array<const char*,3> targets; };
    static constexpr Variant variants[]={
        {"mmd2.a",{"b_mouth.mouth_024","b_mouth.mouth_032","b_mouth.mouth_019"}},
        {"mmd2.i",{"b_mouth.mouth_025","b_mouth.mouth_020","b_mouth.mouth_015"}},
        {"mmd2.u",{"b_mouth.mouth_021","b_mouth.mouth_018","b_mouth.mouth_010"}},
        {"mmd2.o",{"b_mouth.mouth_023","b_mouth.mouth_008","b_mouth.mouth_007"}},
        {"mmd2.smile_eyes",{"b_eye.eye_003","b_eye.eye_002",nullptr}}
    };
    int index{},direct=-1,semantic=-1;
    std::array<int,3> authored{-1,-1,-1};
    bool mouth{};
    float saved{};
    bool Mapped() const {return direct>=0 || semantic>=0;}
    static int Find(const std::vector<std::string>& names,const char* key){
        if(!key)return -1;
        const auto it=std::find(names.begin(),names.end(),key);
        return it==names.end()?-1:int(it-names.begin());
    }
    static std::vector<FaceBinding> Bind(const std::vector<std::string>& source,const std::vector<std::string>& model){
        std::vector<FaceBinding> plan(model.size());
        for(int i=0;i<int(model.size());++i){
            auto& b=plan[i];
            b.index=i;b.direct=Find(source,model[i].c_str());
            b.mouth=model[i].starts_with("b_mouth.");
        }
        for(auto& v:variants){
            const int col=Find(source,v.name);
            if(col<0)continue;
            for(auto name:v.targets){
                const auto target=Find(model,name);
                if(target<0)continue;
                auto& b=plan[target];
                b.semantic=col;
                for(int k=0;k<3;k++)b.authored[k]=Find(source,v.targets[k]);
                break;
            }
        }
        const bool ownsMouth=std::any_of(plan.begin(),plan.end(),[](auto& b){return b.mouth&&b.Mapped();});
        std::erase_if(plan,[&](auto& b){return !b.Mapped() && !(ownsMouth && b.mouth);});
        return plan;
    }
    float Sample(const MotionClip& clip,float frame,float strength=1) const {
        const size_t first=size_t(frame), last=std::min(first+1,size_t(clip.total_frames-1));
        const auto channels=clip.blendshape_names.size();
        auto at=[&](int column){
            if(column<0)return 0.f;
            return std::lerp(clip.blendshape_weights[first*channels+column],
                clip.blendshape_weights[last*channels+column],frame-float(first));
        };
        float v=at(direct);
        if(semantic>=0 && std::none_of(authored.begin(),authored.end(),[&](int col){return at(col)>.005f;}))
            v=std::max(v,at(semantic));
        return 100.f*std::clamp(v*strength,0.f,1.f);
    }
};
}

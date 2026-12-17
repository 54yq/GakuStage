#pragma once
#include "GkJsonLite.hpp"
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GakuStage {
// A short-lived plan for one bound timeline. Never retain Unity pointers across mounts.
struct LiveWarmup {
    using Value = GakuMotion::jsonlite::Value;
    std::map<std::wstring, std::vector<std::string>> materials;
    std::set<void*> visited, textures;
    unsigned matched{}, passes{}, resident{}, cameras{};
    bool Read(const Value& profile, size_t count) {
        const auto* plan=profile.Find("warmup");
        if (!plan || plan->IntPath("cameras",-1)!=int(count)) return false;
        const auto stage=profile.StringPath("stage","");
        const auto timeline=profile.StringPath("timeline","");
        if (plan->IntPath("version",0)==1) {
            if (stage!="env_3d_live_hmsz006-00-noon" ||
                timeline!="tln_live_hmsz-006-stage-performance.bundle" || !count) return false;
        } else if (plan->IntPath("version",0)!=2 || stage.empty() || timeline.empty() ||
                   stage!=plan->StringPath("stage","") || timeline!=plan->StringPath("timeline","")) return false;
        const auto* rows=plan->Find("materials");
        if (!rows || !rows->IsArray() || rows->Size()>256) return false;
        for (const auto& row : rows->arrayItems) {
            const auto name=row.StringPath("name","");
            const auto* slots=row.Find("slots");
            if (!name.starts_with("eff_ps_live_mat_") || name.size()>160 ||
                !slots || !slots->IsArray() || !slots->Size() || slots->Size()>8) return false;
            auto& list=materials[std::wstring(name.begin(),name.end())];
            if (!list.empty()) return false;
            for (const auto& slot : slots->arrayItems) {
                auto key=slot.StringPath("key","");
                if (key!="_NoiseMap" && key!="_CrunchTex" && key!="_DistortionTex" && key!="_BaseMap") return false;
                list.push_back(key);
            }
        }
        return true;
    }
    template<class Name, class Passes, class Get, class Touch>
    void Material(void* m, Name name, Passes passCount, Get get, Touch touch) {
        if (!m || !visited.insert(m).second) return;
        auto it=materials.find(name(m));
        if (it==materials.end()) return;
        ++matched;
        if (passCount(m)>0) ++passes;
        for (const auto& key : it->second) {
            void* texture=get(m,key.c_str());
            if (texture && textures.insert(texture).second && touch(texture)) ++resident;
        }
    }
};
}

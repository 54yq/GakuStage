#include "../src/NativeActorMotionVariants.hpp"
#include <cassert>
#include <iostream>

using namespace GakuStage;
using GakuMotion::jsonlite::Value;

static Value parse(const std::string& json) {
    Value value;
    std::string error;
    if (!GakuMotion::jsonlite::ParseText(json,value,error)) throw std::runtime_error(error);
    return value;
}

int main(int argc, char** argv) {
    const auto regular = parse(R"({"timeline":"tln_live_all-099-stage-performance.bundle",
        "actorFaceVariants":[{"slot":0,"character":"hume"},{"slot":0,"character":"hume"},
        {"slot":0,"character":"ssmk"},{"slot":1,"character":"jsna"},{"slot":0,"character":"../../"}]})");
    const auto ending = parse(R"({"timeline":"tln_live_cmmn_all-099-normal-001-stage-performance.bundle",
        "actorFaceVariants":[{"slot":0,"character":"hume"}]})");
    const auto unit = parse(R"({"actorFaceVariants":[{"slot":1,"character":"fktn",
        "authoredMotion":"mot_live_chr_hume_unit-099_01_in","asset":"gakustage_face_mot_live_chr_fktn_unit-099_00_in"}]})");
    const auto bad = parse(R"({"timeline":"tln_live_../test-stage-performance.bundle",
        "actorFaceVariants":[{"slot":0,"character":"hume"}]})");
    assert(NativeVocalSources(regular) == std::vector<std::string>({
        "mot_live_chr_cmmn_all-099-hume_00_in","mot_live_chr_cmmn_all-099-ssmk_00_in"}));
    assert(NativeVocalSources(ending) == std::vector<std::string>{"mot_live_chr_cmmn_all-099-hume-normal-001_00_in"});
    assert(NativeVocalSources(unit) == std::vector<std::string>{"mot_live_chr_fktn_unit-099_00_in"});
    assert(NativeVocalSources(bad).empty());
    assert(NativeVocalSources(parse("{}")).empty());
    // A local audit can pipe all installed profiles with the actual expected package ids.
    if (argc == 2 && std::string_view(argv[1]) == "--profiles") {
        std::string json;
        size_t count=0;
        while (std::getline(std::cin,json)) {
            auto row = parse(json);
            auto names = NativeVocalSources(*row.Find("profile"));
            auto* expected = row.Find("sources");
            assert(expected && names.size() == expected->Size());
            for (size_t i=0; i<names.size(); ++i)
                assert(names[i] == expected->At(i)->AsString(""));
            ++count;
        }
        assert(count>0);
        std::cout << count << " profile(s) checked\n";
    }
}

#include "../src/ExamCue.hpp"
#include <cassert>
#include <cstdio>
#include <iterator>

int main() {
    using namespace GakuStage;
    static_assert(std::size(ExamCues)==15);
    assert(!FindExamCue("") && !FindExamCue("../audition") && !FindExamCue("sud_bgm_produce_unknown"));
    for(const auto& cue:ExamCues) {
        assert(FindExamCue(cue.name)==&cue);
        const auto loop=cue.Loop(),end=cue.Length(),span=end-loop;
        assert(loop>0 && span>0);
        assert(cue.Block(0)==0 && cue.SeekMs(0)==0);
        assert(cue.Block(loop)==1 && cue.SeekMs(loop)==std::lround(loop*1000.));
        assert(cue.Block(loop-.001)==0);
        assert(cue.Position(end-.01,true)==end-.01);
        assert(std::abs(cue.Position(end,true)-loop)<1e-7);
        assert(std::abs(cue.Position(end+span*5+.125,true)-loop-.125)<1e-7);
        assert(cue.Position(end+.01,false)==end);
        assert(cue.Position(-1,true)==0);
        for(double t=0.;t<end;t+=.233) {
            const auto native=cue.SeekMs(t)-(cue.Block(t)?std::lround(loop*1000.):0);
            const double seek=cue.Readback(t,native);
            assert(std::abs(t-seek)<.00101);
        }
    }
    std::puts("PASS 15 native cue clocks and seek offsets");
}

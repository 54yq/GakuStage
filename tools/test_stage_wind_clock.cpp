#include "../src/StageWindClock.hpp"
#include <cassert>
#include <cstdio>
#include <limits>

using Clock=GakuStage::external::StageWindClock;
int main(){
    const Clock::Sample source{0,0,0,.879588f,.087156f,-.467685f,4,3,1.6f,.3f,0,70,1,.085f,0,0,0};
    int checked=0;
    for(float start:{0.f,3.2f,137.f,600.f,3600.f}){
        float job=start;
        for(int i=0;i<16+141;++i){
            const float dt=1.f/60;
            job+=dt;
            const double t=Clock::StepTime(i<16?136.4:136.4+(i-15)/60.,std::max(0,15-i),dt);
            assert(std::abs(t-(136.4+(i-15)/60.))<1e-6);
            auto target=source;
            assert(Clock::Align(target,job,t));
            for(int j=0;j<17;++j){
                if(j==7 || j==9 || j==13 || j==16){
                    for(float pos:{-2.f,0.f,.73f,1.f,1.85f})
                        assert(std::abs((pos*target[j])*job-pos*source[j]*t)<.0002);
                }else assert(source[j]==target[j]);
            }
            ++checked;
        }
    }
    assert(Clock::StepTime(.01,15,1.f/60)==0);
    auto target=source;
    std::array<Clock::Span,3> clips{{{0,30},{30,34.3},{44,50}}};
    for(double t:{0.,29.999,30.,34.299,44.}) assert(Clock::Active(clips,t));
    for(double t:{-1.,34.3,40.,50.,double(NAN)}) assert(!Clock::Active(clips,t));
    // Agitato: a stale active flag after the second ControlTrack must
    // neither re-open the window nor prevent a backwards seek into it.
    const std::array<Clock::Span,2> agitato{{{0.,10.5},{64.21666666666667,65.45}}};
    for(double t:{0.,10.49,64.23,65.44,64.74}) assert(Clock::Active(agitato,t));
    for(double t:{10.5,63.57,65.45,65.74,81.44}) assert(!Clock::Active(agitato,t));
    for(int frame=0;frame<1000;++frame)
        assert(!Clock::Active(agitato,65.71+frame/60.));
    assert(source[7]==3);
    for(float invalid:{0.f,-1.f,NAN,INFINITY}){
        assert(!Clock::Align(target,invalid,137) && target==source);
    }
    assert(!Clock::Align(target,1,NAN) && target==source);
    assert(!Clock::Align(target,1,-1) && target==source);
    assert(Clock::Align(target,10,0) && target[7]==0 && target[9]==0 && target[13]==0);
    printf("PASS: %d prewarm and continuous samples, spatial noise and wave products, invalid clocks\n",checked);
}

#include "../src/VocalCrossfade.hpp"
#include <cassert>
#include <cstdio>
struct Voice {
    bool ready=false;
    float value=0;
    bool Ready() const {return ready;}
    void Volume(float v){value=v;}
    void Swap(Voice& other){std::swap(*this,other);}
    void Reset(){assert(value==0);ready=false;}
};
int main(){
    using Fade=GakuStage::VocalCrossfade<Voice>;
    for(float master:{1.f,.78f,.01f,0.f}){
        Voice old{true,master}, next{true,0};
        Fade f;
        f.Begin(old,20);
        float last=0;
        double peak=0;
        for(int i=0;i<=28800;++i){
            f.Update(next,20.+i/48000.,master,true,false);
            assert(next.value>=last && f.outgoing.value>=0);
            last=next.value;
            const auto sum=next.value+f.outgoing.value;
            assert(std::abs(sum-master)<1e-7);
            const double pcm=std::cos(i*0.25);
            double mixed=pcm*next.value+pcm*f.outgoing.value;
            peak=std::max(peak,std::abs(mixed));
            assert(std::abs(mixed-master*pcm)<1e-7);
            if(i==14400) assert(next.value==master*.5f);
        }
        assert(!f.Active() && next.value==master);
        printf("master %.3f peak %.7f\n",master,peak);
    }
    for(bool seek:{false,true}){
        Voice old{true,1},next{true,0};
        Fade f;
        f.Begin(old,0);
        f.Update(next,.1,0,true,false);
        assert(next.value==0 && f.outgoing.value==0);
        f.Update(next,.2,.6f,true,false);
        assert(next.value+f.outgoing.value==.6f);
        f.Update(next,.21,.6f,seek,seek);
        assert(!f.Active() && next.value==.6f);
    }
    puts("PASS");
}

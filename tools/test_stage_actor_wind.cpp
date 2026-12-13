#include "StageActorWind.hpp"
#include <cassert>
#include <cstdio>
using GakuStage::external::StageActorWind;
struct Bridge {
    bool ReadBool(void*,void* root){return root!=nullptr;}
    template<class T>T ReadValue(void*,void* root){return reinterpret_cast<T>(root);}
};
struct Playback {
    StageActorWind::List* roots[3]{};
    void* WindJobRoot(int actor){return &roots[actor-1];}
};
struct Wind {
    StageActorWind::Slots managerForSlot{0,0,0};
    bool enabled=true,frameValid=true,muted=false;
    int activeCount=1;
    void *validRoot{},*jobData{};
    template<class Step> bool EvaluateDirector(Bridge&,double,Step step){return step();}
};
int main(){
    Bridge il;
    Playback playback;
    Wind wind;
    StageActorWind sw;
    const StageActorWind::Slots bound{1,2,3};
    StageActorWind::List lists[3]{};
    unsigned char data[3][6]{};
    for(int i=0;i<3;++i){
        lists[i]={data[i],3,3};
        playback.roots[i]=&lists[i];
        data[i][1]=data[i][5]=1;
        data[i][0]=9;
        assert(sw.follow[i]);
    }
    sw.listOffset=0;sw.stride=2;sw.flag=1;
    for(auto ids:{StageActorWind::Slots{0,0,0},StageActorWind::Slots{1,0,1},StageActorWind::Slots{1,2,0}}){
        wind.managerForSlot=ids;
        for(int mask=0;mask<8;++mask){
            for(int i=0;i<3;++i) sw.follow[i]=(mask>>i)&1;
            int calls=0;
            bool ok=sw.Director(il,wind,playback,bound,137,[&](){
                ++calls;
                for(int i=0;i<3;++i){
                    assert(!sw.manual[ids[i]]);
                    const bool on=sw.Follow(i,true,ids);
                    assert((on && data[i][1])==sw.follow[i]);
                    assert((on && data[i][5])==sw.follow[i]);
                    assert(data[i][0]==9 && data[i][3]==0);
                }
                return false;
            });
            assert(calls==1 && !ok);
            for(int i=0;i<3;++i){
                assert(sw.Follow(i,false,ids)==sw.follow[i]);
                assert(data[i][1]==1 && !data[i][3] && data[i][5]==1);
            }
        }
    }
    wind.managerForSlot={0,0,0};
    sw.follow={false,true,true};
    auto fallback=[&](){return sw.manual[0] && data[0][1]==1;};
    lists[0].count=4;
    assert(sw.Director(il,wind,playback,bound,137,fallback));
    lists[0].count=3;
    playback.roots[1]=&lists[0];
    assert(sw.Director(il,wind,playback,bound,137,fallback));
    playback.roots[1]=&lists[1];
    sw.listOffset=-1;
    assert(sw.Director(il,wind,playback,bound,137,fallback));
    sw.listOffset=0;
    assert(sw.Director(il,wind,playback,bound,137,[&](){
        data[0][3]=1;
        return data[0][1]==0 && data[1][1]==1;
    }));
    assert(data[0][1] && data[0][3]);
    std::puts("PASS: 24 switch/manager combinations, restore, alias, invalid layout, changed flags");
}

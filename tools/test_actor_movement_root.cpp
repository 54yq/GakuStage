#include "../src/ActorMovementRoot.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

struct Node { std::wstring_view name; Node* parent; };
int main() {
    Node body{L"Root_Body"}, other{L"Other"}, move{L"Move",&body}, second{L"Move",&body};
    Node unrelated{L"Move",&other}, detached{L"Move"}, bone{L"Hips",&body};
    auto check = [](std::vector<void*> nodes, Node* expected, int parents) {
        int reads=0, names=0;
        auto result=GakuStage::UniqueActorMovementRoot(nodes.data(), nodes.size(),
            [&](void* p,std::wstring_view s){++names; return static_cast<Node*>(p)->name==s;},
            [&](void* p){++reads; return static_cast<Node*>(p)->parent;});
        assert(result==expected && reads==parents);
        if(nodes.size()==1000) std::printf("1000 nodes: %d name reads, %d parent reads\n",names,reads);
    };
    check({},nullptr,0);
    check({nullptr,&detached,&unrelated},nullptr,2);
    check({&unrelated,&move,&bone},&move,2);
    check({&move,&second},nullptr,2);
    check({&second},&second,1);
    std::vector<void*> rig(1000,&bone);
    rig.back()=&move;
    check(rig,&move,1);
}

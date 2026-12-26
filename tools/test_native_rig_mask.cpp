#include "../src/NativeRigMask.hpp"
#include <cassert>
#include <iostream>
#include <sstream>
#include <string>

using namespace GakuStage::RigMask;

int main(int argc, char**) {
    constexpr auto T=L"UnityEngine.Transform";
    constexpr auto tongue=L"Root_Body/Reference/Head/Head_Face/Tongue1";
    const auto tongue2=std::wstring(tongue)+L"/Tongue2";
    Plan p;
    p.Include(Kind::Tongue,T,tongue,L"Tongue1");
    p.Include(Kind::Tongue,T,tongue2,L"Tongue2");
    p.Include(Kind::Tongue,T,L"Root_Body/Reference/Head/Jaw",L"Jaw");
    assert(p.changed && !p.active.at(tongue) && !p.active.at(tongue2));
    assert(p.active.at(L"") && p.active.at(L"Root_Body/Reference/Head"));
    assert(p.active.at(L"Root_Body/Reference/Head/Jaw"));
    assert(!Suppress(Kind::Tongue,T,L"Prop/Head_Face/Tongue10",L"Tongue10"));
    assert(!Suppress(Kind::Tongue,L"Renderer",tongue,L"Tongue1"));
    assert(!Suppress(Kind::Secondary,T,tongue,L"Tongue1"));
    assert(Suppress(Kind::Secondary,T,L"Root_Body/Reference/Coat01_S",L"Coat01_S"));
    assert(Suppress(Kind::Secondary,T,L"Head/Head_Hair/Front_S",L"Front_S"));
    for (auto suffix : {L"_E",L"_I",L"_O"}) {
        auto name=std::wstring(L"Skirt")+suffix;
        assert(!Suppress(Kind::Secondary,T,std::wstring(L"Root_Body/Reference/")+name,name));
    }
    assert(!Suppress(Kind::Secondary,T,L"Prop/Skirt_S",L"Skirt_S"));
    assert(!Suppress(Kind::Secondary,T,L"Root_Body/Reference/Arm_S",L"Arm_S"));
    // Optional tab-separated, UTF-8 binding observations from a local resource
    // audit. Selectors only inspect ASCII substrings and the terminal bone name.
    size_t tested=0, removed=0;
    std::string line;
    while (argc>1 && std::getline(std::cin,line)) {
        std::istringstream stream(line);
        auto next=[&] {
            std::string s;
            if (!std::getline(stream,s,'\t')) throw std::runtime_error("invalid observation");
            return std::wstring(s.begin(),s.end());
        };
        auto kind=next(), type=next(), path=next(), name=next(), expected=next();
        const bool drop=Suppress(kind==L"tongue" ? Kind::Tongue : Kind::Secondary,type,path,name);
        if (drop!=(expected==L"1")) return 1;
        ++tested;
        removed+=drop;
    }
    std::cout<<"native rig checks passed, bindings="<<tested<<" removed="<<removed<<"\n";
}

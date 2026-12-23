// SPDX-License-Identifier: GPL-3.0-only
// Adapted 2026-12-20 from gkms-localify-dmm 3.6.3+gaku.1 and local Stage changes.
// Stage-only scheduling, metadata and host integration. See THIRD_PARTY_NOTICES.md.
#pragma once
#include "../StageSwing.h"
namespace GakuStage::Swing {
namespace StageControl {
    inline std::mutex mutex;
    inline StageSwingPolicy policy;
    inline unsigned generations[3]{};
    inline unsigned offset{},bytes{},validOffset{};
    inline std::atomic<uint64_t> matches{},steps{},holds{},repaired{},warmSteps{},invalid{},duplicates{};
    inline std::atomic<bool> installed{};
    inline std::atomic<const void*> keys[3]{};
    struct Scope {
        StageSwingSlot slot{};
        unsigned generation{}, mode{}, hz{}, warm{}, seek{}, index{};
        bool smooth{};
        unsigned char* dst{};
        unsigned char previous[1024];
        Scope(void* skeleton,const void* list) {
            if(!list)return;
            for(unsigned i=0;i<3;i++)if(keys[i].load()==list){
                std::lock_guard lock(mutex);
                if(policy.slots[i].list!=list)continue;
                generation=generations[i];slot=policy.slots[i]; index=i;
                mode=policy.mode; hz=mode==1?policy.hz:60;
                smooth=policy.interpolate!=0;warm=policy.warm;seek=policy.seek;
                ++matches;
                break;
            }
            // A job built before manageData was assigned may still have an
            // unbound stream property. Borrow only this same rig's valid handles.
            if(!slot.list || !slot.bytes || !offset || bytes!=slot.bytes ||
                bytes>sizeof(previous)||validOffset>=bytes||!slot.binding[validOffset])return;
            auto* current=static_cast<unsigned char*>(skeleton)+offset;
            if(current[validOffset])return;
            ++invalid;
            dst=current;
            std::memcpy(previous,dst,bytes);
            std::memcpy(dst,slot.binding,bytes);
            ++repaired;
        }
        ~Scope(){if(dst)std::memcpy(dst,previous,bytes);}
    };
}
inline bool Update(const StageSwingPolicy* p,StageSwingStats* s){
    using namespace StageControl;
    std::lock_guard lock(mutex);
    if(p){
        if(p->size!=sizeof(*p)||p->mode>3||p->hz<15||p->hz>240)return false;
        for(auto& slot:p->slots)if(slot.bytes>sizeof(slot.binding))return false;
        for(unsigned i=0;i<3;++i)
            if(policy.slots[i].list!=p->slots[i].list)++generations[i];
        policy=*p;
        for(int i=0;i<3;++i)keys[i].store(p->slots[i].list);
    }
    if(s){
        *s={matches.load(),steps.load(),holds.load(),repaired.load(),warmSteps.load(),invalid.load(),duplicates.load(),
            unsigned(installed.load()),unsigned(Output::Ready()),0};
        for(auto& k:keys)if(k.load())++s->bound;
    }
    return true;
}

}

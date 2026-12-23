// SPDX-License-Identifier: GPL-3.0-only
// Adapted 2026-12-20 from gkms-localify-dmm 3.6.3+gaku.1 and local Stage changes.
// Stage-only scheduling, metadata and host integration. See THIRD_PARTY_NOTICES.md.
#pragma once
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <array>
#include <mutex>
#include <optional>
#include <set>
#include <unordered_map>
#include <vector>
#include <cstring>
#include "SwingOutput.inl"
#include "StageSwingScope.hpp"

namespace GakuStage::Swing {
    // 游戏物理按“每步 1/60 秒”调校（原代码里的常量 0.01667）
    constexpr float kStep = 0.01667f;
    // 卡顿后单帧最多补算的步数，超过的部分直接丢弃，避免越补越卡
    constexpr int kMaxStepsPerFrame = 4;
    // 连续这么多帧都推进过物理（帧率不高于 60），推进帧直接输出最新结果，不做插值，与原版 60 帧一致
    constexpr int kFramesWithoutHoldForDirect = 30;
    // 值类型字段偏移需要减去对象头
    constexpr std::int32_t kObjectHeaderSize = 0x10;

    using InvokeOriginal = void (*)(void* context);

    // Unity.Collections 的 UnsafeList<T> 头部（NativeList 字段里存的是指向它的指针）
    struct UnsafeListHead {
        std::uint8_t* ptr;
        std::int32_t length;
        std::int32_t capacity;
    };

    // ActorAnimationSwingJobSkeleton 布局，启动时从 il2cpp 读取
    struct Layout {
        std::size_t dynamicBones = 0;
        std::size_t staticBones = 0;
        std::size_t chainBones = 0;
        std::size_t breastBones = 0;
        std::size_t time = 0;  // _time：风力噪声用的累计时间，每次 ProcessAnimation 都会 += deltaTime
        std::size_t dynamicBoneSize = 0;
        std::size_t chainBoneSize = 0;
        std::size_t breastBoneSize = 0;
    };

    using GetDeltaTimeFn = float (*)(void* stream);
    Layout layout{};
    GetDeltaTimeFn getDeltaTime = nullptr;
    bool available = false;
    struct Region {
        UnsafeListHead* list = nullptr;
        std::size_t elementSize = 0;

        [[nodiscard]] std::size_t Bytes() const {
            if (!list || !list->ptr || list->length <= 0 || list->length > list->capacity || list->length > 65536) return 0;
            return static_cast<std::size_t>(list->length) * elementSize;
        }
    };

    // 物理状态全部在这三个列表的缓冲区里（反汇编确认原函数不写 Job 结构体本身，_time 除外）
    struct Regions {
        std::array<Region, 3> items{};

        [[nodiscard]] std::size_t TotalBytes() const {
            std::size_t total = 0;
            for (const auto& r : items) total += r.Bytes();
            return total;
        }

        void Save(std::vector<std::uint8_t>& out) const {
            out.resize(TotalBytes());
            std::size_t offset = 0;
            for (const auto& r : items) {
                const auto bytes = r.Bytes();
                if (bytes) std::memcpy(out.data() + offset, r.list->ptr, bytes);
                offset += bytes;
            }
        }

        void Load(const std::vector<std::uint8_t>& in) const {
            std::size_t offset = 0;
            for (const auto& r : items) {
                const auto bytes = r.Bytes();
                if (bytes) std::memcpy(r.list->ptr, in.data() + offset, bytes);
                offset += bytes;
            }
        }

        [[nodiscard]] bool Equals(const std::vector<std::uint8_t>& in) const {
            if (in.size() != TotalBytes()) return false;
            std::size_t offset = 0;
            for (const auto& r : items) {
                const auto bytes = r.Bytes();
                if (bytes && std::memcmp(r.list->ptr, in.data() + offset, bytes) != 0) return false;
                offset += bytes;
            }
            return true;
        }

        // 缓冲区地址和长度，任何一项变化都视为游戏重建了骨骼
        [[nodiscard]] std::array<std::uintptr_t, 6> Signature() const {
            std::array<std::uintptr_t, 6> sig{};
            for (std::size_t i = 0; i < items.size(); ++i) {
                const auto& r = items[i];
                sig[i * 2] = reinterpret_cast<std::uintptr_t>(r.list ? r.list->ptr : nullptr);
                sig[i * 2 + 1] = r.list ? static_cast<std::uintptr_t>(r.list->length) : 0;
            }
            return sig;
        }
    };

    // 每个角色一份
    struct State {
        unsigned schedule{},lastSeek{};
        float accumulator = 0.0f;
        std::vector<std::uint8_t> committed;  // 最近一次推进后的状态
        std::vector<std::uint8_t> previous;   // 最近一次推进前的状态
        std::array<std::uintptr_t, 6> signature{};
        bool valid = false;
        unsigned generation{};
        // 平滑插值：最近两次推进后的骨骼输出
        Output::Sample samplePrevious;
        Output::Sample sampleCurrent;
        int framesWithoutHold = 0;  // 连续多少帧每帧都推进（帧率不高于 60 时不需要插值）
    };
    State states[3];
    std::mutex stateLocks[3];
    Regions CollectRegions(void* skeleton) {
        const auto base = static_cast<std::uint8_t*>(skeleton);
        const auto list = [base](std::size_t offset) {
            return *reinterpret_cast<UnsafeListHead**>(base + offset);
        };
        Regions regions;
        regions.items[0] = { list(layout.dynamicBones), layout.dynamicBoneSize };
        regions.items[1] = { list(layout.chainBones), layout.chainBoneSize };
        regions.items[2] = { list(layout.breastBones), layout.breastBoneSize };
        return regions;
    }

    float& TimeField(void* skeleton) {
        return *reinterpret_cast<float*>(static_cast<std::uint8_t*>(skeleton) + layout.time);
    }

    void Run(void* skeleton, void* stream, InvokeOriginal invoke, void* context) {
        if (!available || !skeleton || !stream) return invoke(context);

        const auto regions = CollectRegions(skeleton);
        const void* key = regions.items[0].list ? static_cast<const void*>(regions.items[0].list)
                                                : static_cast<const void*>(regions.items[2].list);
        StageControl::Scope stage(skeleton,key);
        const bool controlled=stage.slot.list!=nullptr;
        if(!controlled)return invoke(context);
        std::unique_lock lock(stateLocks[stage.index],std::try_to_lock);
        if(!lock)return invoke(context);
        auto& state=states[stage.index];
        if(state.generation!=stage.generation){
            state={};
            state.generation=stage.generation;
        }
        if(!regions.TotalBytes())return invoke(context);
        if(controlled && stage.mode==2){
            auto& original=state;
            original.valid=false;
            original.lastSeek=stage.seek;
            return invoke(context);
        }
        const float interval=controlled ? 1.f/float(stage.hz) : kStep;
        const bool capped=controlled && stage.mode==3;
        const unsigned schedule=controlled?(stage.hz*2u+unsigned(stage.smooth)+(capped?512u:0u)):0u;
        const bool jumped=controlled && stage.seek!=state.lastSeek;
        if(schedule!=state.schedule||jumped){
            state.valid=false;
            state.schedule=schedule;
            state.lastSeek=stage.seek;
            state.framesWithoutHold=0;
        }
        const float deltaTime = getDeltaTime(stream);
        const auto signature = regions.Signature();
        const bool smooth = Output::Ready() && (!controlled || stage.smooth);

        // 物理修复：缓冲区和上次离开时不一致：游戏在外部重置 / 预热 / 重建过骨骼。
        // 这一帧完全按原逻辑执行，然后以结果重新建立状态。
        const bool deltaUsable = std::isfinite(deltaTime) && deltaTime >= 0.0f && deltaTime < 1.0f;
        if (!state.valid || !deltaUsable || state.signature != signature || !regions.Equals(state.committed)) {
            if(!capped && jumped && stage.warm && deltaUsable && deltaTime>0 && deltaTime<0.05f){
                float savedTime=TimeField(skeleton);
                for(int n=0;n<3;++n){invoke(context);TimeField(skeleton)=savedTime;}
                if(!stage.index)StageControl::warmSteps+=3;
            }
            invoke(context);
            if(controlled&&!stage.index&&deltaTime>0)++StageControl::steps;
            regions.Save(state.committed);
            state.previous = state.committed;
            state.signature = regions.Signature();
            state.accumulator = 0.0f;
            state.valid = true;
            if (smooth) {
                Output::Capture(skeleton, stream, state.sampleCurrent);
                state.samplePrevious = state.sampleCurrent;
            }
            else {
                state.sampleCurrent.valid = false;
            }
            return;
        }

        // 四舍五入决定步数：60 fps 下帧间隔略有抖动也能稳定每帧一步
        // Ceiling mode discards slow-frame debt without changing the wind clock.
        state.accumulator += capped && deltaTime>=interval ? interval : deltaTime;
        int steps = static_cast<int>(std::floor(state.accumulator / interval + 0.5f));
        const int stepLimit=capped?1:(controlled && stage.hz>120?8:kMaxStepsPerFrame);
        if (steps > stepLimit) {
            steps = stepLimit;
            state.accumulator = 0.0f;
        }
        else {
            state.accumulator -= static_cast<float>(steps) * interval;
        }

        // 两次采样之间的位置：推进后余量在 [-0.5, 0.5) 步之间，对应 alpha 0..1
        const auto alphaNow = [&state,interval] {
            const float a = state.accumulator / interval + 0.5f;
            return a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
        };

        if(controlled && !stage.index && deltaTime>0){
            StageControl::steps+=steps;
            if(!steps)++StageControl::holds;
        }
        if (steps == 0) {
            // 本帧物理不推进
            if (smooth && state.sampleCurrent.valid && Output::CanWrite(state.sampleCurrent, stream)) {
                // 不运行物理，在最近两次推进的输出之间插值。_time 仍按原函数的方式累加（风力噪声用）
                TimeField(skeleton) += deltaTime;
                Output::WriteBlend(state.samplePrevious, state.sampleCurrent, alphaNow(), stream);
                state.framesWithoutHold = 0;
                return;
            }
            // 退回：从上一步之前的状态出发，用当前动画姿态重算最近一步并输出，然后还原
            regions.Load(state.previous);
            invoke(context);
            regions.Load(state.committed);
            state.framesWithoutHold = 0;
            return;
        }

        // 缓冲区此时就是 committed。多步时原函数会多次给 _time 加 deltaTime，结束后按一次的量修正
        const float timeBefore = TimeField(skeleton);
        for (int i = 0; i < steps; ++i) {
            state.previous.swap(state.committed);
            invoke(context);
            regions.Save(state.committed);
        }
        if (steps > 1) TimeField(skeleton) = timeBefore + deltaTime;

        // 记下这一步的输出，并按余量写回插值后的姿态（推进后 alpha 很小，接近上一次采样）
        if (smooth) {
            std::swap(state.samplePrevious, state.sampleCurrent);
            Output::Capture(skeleton, stream, state.sampleCurrent);
            if (!state.samplePrevious.valid) state.samplePrevious = state.sampleCurrent;
            if (state.framesWithoutHold < kFramesWithoutHoldForDirect) {
                ++state.framesWithoutHold;
                Output::WriteBlend(state.samplePrevious, state.sampleCurrent, alphaNow(), stream);
            }
        }
    }
    void Enter(void* skeleton, void* stream, InvokeOriginal invoke, void* context) {
        // A managed wrapper can forward to Burst. Do not schedule the same
        // skeleton twice within that call. Independent nested jobs still run.
        static thread_local void* current=nullptr;
        if(skeleton && current==skeleton){
            ++StageControl::duplicates;
            return invoke(context);
        }
        struct Restore {void*& ptr;void* value;~Restore(){ptr=value;}} restore{current,current};
        current=skeleton;
        Run(skeleton,stream,invoke,context);
    }
    struct ModuleView {
        std::uint8_t* base = nullptr;
        std::uint8_t* textBegin = nullptr;
        std::uint8_t* textEnd = nullptr;
        std::vector<std::pair<std::uint8_t*, std::uint8_t*>> dataRanges;
    };

    bool OpenModule(const wchar_t* name, ModuleView& view) {
        view.base = reinterpret_cast<std::uint8_t*>(GetModuleHandleW(name));
        if (!view.base) return false;
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(view.base);
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(view.base + dos->e_lfanew);
        auto section = IMAGE_FIRST_SECTION(nt);
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
            const auto begin = view.base + section->VirtualAddress;
            const auto end = begin + section->Misc.VirtualSize;
            if (section->Characteristics & IMAGE_SCN_MEM_EXECUTE) {
                view.textBegin = begin;
                view.textEnd = end;
            }
            else if (!(section->Characteristics & IMAGE_SCN_MEM_WRITE)) {
                view.dataRanges.emplace_back(begin, end);
            }
        }
        return view.textBegin != nullptr;
    }

    // 用异常展开表找地址所在函数的入口（沿 chained unwind info 找到主函数）
    std::uint8_t* FunctionStart(std::uint8_t* address) {
        DWORD64 imageBase = 0;
        auto entry = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(address), &imageBase, nullptr);
        for (int guard = 0; entry && guard < 32; ++guard) {
            const auto info = reinterpret_cast<const std::uint8_t*>(imageBase + entry->UnwindData);
            const std::uint8_t flags = info[0] >> 3;
            if (!(flags & UNW_FLAG_CHAININFO)) break;
            const std::uint8_t codeCount = info[2];
            const auto chained = reinterpret_cast<const RUNTIME_FUNCTION*>(info + 4 + ((codeCount + 1) & ~1) * 2);
            entry = const_cast<PRUNTIME_FUNCTION>(chained);
        }
        return entry ? reinterpret_cast<std::uint8_t*>(imageBase + entry->BeginAddress) : nullptr;
    }
    struct BurstTargets {
        std::vector<void*> processAnimation;
        // 与 processAnimation 一一对应（识别失败为 nullptr）
        std::vector<void*> staticBones;
        std::vector<void*> breastBones;
        std::vector<void*> dynamicBones;
    };

    BurstTargets FindBurstTargets() {
        BurstTargets result;
        ModuleView view;
        if (!OpenModule(L"lib_burst_generated.dll", view)) return result;

        // 1. 常量位置
        std::uint32_t bits;
        std::memcpy(&bits, &kStep, sizeof(bits));
        std::vector<std::uint8_t*> constants;
        for (const auto& [begin, end] : view.dataRanges) {
            for (auto p = begin; p + 4 <= end; p += 4) {
                std::uint32_t v;
                std::memcpy(&v, p, 4);
                if (v == bits) constants.push_back(p);
            }
        }
        if (constants.empty()) return result;

        // 2. 引用常量的函数
        std::set<std::uint8_t*> users;
        for (auto p = view.textBegin; p + 4 <= view.textEnd; ++p) {
            std::int32_t disp;
            std::memcpy(&disp, p, 4);
            for (const auto c : constants) {
                // disp32 在指令末尾，或后面还跟一个 imm8
                if (p + 4 + disp == c || p + 5 + disp == c) {
                    if (const auto f = FunctionStart(p)) users.insert(f);
                }
            }
        }

        // 3. 直接调用了两个以上 users 的函数
        std::unordered_map<std::uint8_t*, std::vector<std::uint8_t*>> callees;
        for (auto p = view.textBegin; p + 5 <= view.textEnd; ++p) {
            if (*p != 0xE8) continue;
            std::int32_t rel;
            std::memcpy(&rel, p + 1, 4);
            const auto target = p + 5 + rel;
            if (!users.contains(target)) continue;
            if (const auto caller = FunctionStart(p)) {
                auto& list = callees[caller];
                if (std::find(list.begin(), list.end(), target) == list.end()) list.push_back(target);
            }
        }

        for (const auto& [caller, targets] : callees) {
            if (targets.size() >= 2 && !users.contains(caller)) result.processAnimation.push_back(caller);
        }
        std::sort(result.processAnimation.begin(), result.processAnimation.end());
        return result;
    }

    template<class IL> struct Metadata {
        IL& il;
        HMODULE module=GetModuleHandleW(L"GameAssembly.dll");
        template<class T> T resolve(const char* name){
            return reinterpret_cast<T>(GetProcAddress(module,name));
        }
        void* (*field)(void*,const char*)=resolve<void*(*)(void*,const char*)>("il2cpp_class_get_field_from_name");
        int (*offset)(void*)=resolve<int(*)(void*)>("il2cpp_field_get_offset");
        int (*size)(void*,uint32_t*)=resolve<int(*)(void*,uint32_t*)>("il2cpp_class_value_size");
        void* (*icall)(const char*)=resolve<void*(*)(const char*)>("il2cpp_resolve_icall");
        void* ActorClass(const char* name){return il.FindClass("ActorAnimation",name);}
        int FieldOffset(void* type,const char* name){
            auto f=type?field(type,name):nullptr;
            return f && offset(f)>=16 ? offset(f)-16 : -1;
        }
        int ValueSize(void* type){
            uint32_t alignment{};
            return type?std::max(0,size(type,&alignment)):0;
        }
    };
    inline void* managedTarget{};
    template<class IL> bool Prepare(IL& il){
        if(available)return true;
        Metadata<IL> m{il};
        if(!m.module||!m.field||!m.offset||!m.size||!m.icall)return false;
        auto type=m.ActorClass("ActorAnimationSwingJobSkeleton");
        int n=m.ValueSize(type);
        if(n<=0||n>65536)return false;
        auto assign=[&](size_t& dst,const char* name,int width){
            int off=m.FieldOffset(type,name);
            if(off<0||off>n-width)return false;
            dst=off;
            return true;
        };
        if(!assign(layout.dynamicBones,"dynamicBones",8)||
           !assign(layout.chainBones,"chainBones",8)||
           !assign(layout.breastBones,"breastBones",8)||
           !assign(layout.time,"_time",4))return false;
        layout.dynamicBoneSize=m.ValueSize(m.ActorClass("ActorSwingJobDynamicBone"));
        layout.chainBoneSize=m.ValueSize(m.ActorClass("ActorSwingJobChainBone"));
        layout.breastBoneSize=m.ValueSize(m.ActorClass("ActorSwingJobBreastBone"));
        auto prop=m.ActorClass("ActorAnimationManageProperty");
        int bytes=m.ValueSize(prop), valid=m.FieldOffset(prop,"valid");
        int start=m.FieldOffset(type,"<manageProperty>k__BackingField");
        if(start>0&&bytes>0&&bytes<=1024&&start<=n-bytes&&valid>=0&&valid<bytes){
            StageControl::offset=start;
            StageControl::bytes=bytes;
            StageControl::validOffset=valid;
        }
        getDeltaTime=reinterpret_cast<GetDeltaTimeFn>(m.icall("UnityEngine.Animations.AnimationStream::GetDeltaTime()"));
        auto method=il.classGetMethod(type,"ProcessAnimation",1);
        managedTarget=method?*static_cast<void**>(method):nullptr;
        if(!getDeltaTime||!layout.dynamicBoneSize||!layout.chainBoneSize||!layout.breastBoneSize)return false;
        Output::Init(m);
        return available=true;
    }
}

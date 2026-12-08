#pragma once
#include "GakuBurstBridge.h"

enum { GBB_EVAL_BONES = 10, GBB_EVAL_EVENTS = 32, GBB_EVAL_STACK = 16 };
enum GbbEvaluationPhase {
    GBB_QUARTZ_ENTRY, GBB_QUARTZ_EXIT, GBB_SWING_ENTRY, GBB_SWING_EXIT
};
typedef struct GbbEvaluationEvent {
    uint32_t phase, valid_mask, stream_id, thread_id;
    GbbQuaternion rotation[GBB_EVAL_BONES];
} GbbEvaluationEvent;
typedef struct GbbEvaluationSite {
    uint32_t module, rva;
} GbbEvaluationSite;
typedef struct GbbEvaluationBoneInput {
    uint32_t valid_mask;
    int32_t index, child_index, contacts;
    GbbVector3 stream_anchor, cached_parent, cached_self, speed;
} GbbEvaluationBoneInput;
typedef struct GbbEvaluationDetail {
    uint32_t job_id, stack_count, valid_mask;
    float delta_time, swing_time;
    GbbEvaluationSite stack[GBB_EVAL_STACK];
    GbbEvaluationBoneInput bones[GBB_EVAL_BONES];
} GbbEvaluationDetail;
typedef struct GbbEvaluationTrace {
    uint32_t size, count, dropped, bound_mask;
    int32_t unity_frame, quartz_result;
    GbbEvaluationEvent events[GBB_EVAL_EVENTS];
    GbbEvaluationDetail details[GBB_EVAL_EVENTS];
    uint64_t job_keys[GBB_EVAL_EVENTS];
    uint64_t dynamic_keys[GBB_EVAL_EVENTS];
} GbbEvaluationTrace;
typedef struct GbbEvaluationJobSnapshot {
    uint32_t size, valid_time;
    uint64_t job_key, dynamic_key;
    float swing_time;
    GbbEvaluationBoneInput bones[GBB_EVAL_BONES];
} GbbEvaluationJobSnapshot;

typedef int32_t (GBB_CALL *GbbBeginEvaluationTraceFn)(
    GbbContext, void* const*, uint32_t);
typedef int32_t (GBB_CALL *GbbEndEvaluationTraceFn)(GbbContext, GbbEvaluationTrace*);
typedef int32_t (GBB_CALL *GbbSnapshotEvaluationJobFn)(void*, void*, void* const*,
    uint32_t, GbbEvaluationJobSnapshot*);
enum { GBB_EVAL_CACHE_ROWS = 256 };
typedef struct GbbEvaluationCacheSnapshot {
    uint32_t size, count, total_count;
    uint64_t dynamic_key;
    GbbEvaluationBoneInput rows[GBB_EVAL_CACHE_ROWS];
} GbbEvaluationCacheSnapshot;
typedef int32_t (GBB_CALL *GbbSnapshotEvaluationCacheFn)(void*, GbbEvaluationCacheSnapshot*);
typedef struct GbbSwingIsolationTarget { uint64_t job_key, dynamic_key; } GbbSwingIsolationTarget;
typedef int32_t (GBB_CALL *GbbBeginSwingIsolationFn)(const GbbSwingIsolationTarget*, uint32_t);
typedef uint32_t (GBB_CALL *GbbEndSwingIsolationFn)();
typedef int32_t (GBB_CALL *GbbBeginSwingClockTestFn)(GbbSwingIsolationTarget, float);
typedef uint32_t (GBB_CALL *GbbEndSwingClockTestFn)();
typedef int32_t (GBB_CALL *GbbPrepareStageSwingFn)();
typedef struct GbbStageSwingClockReport {
    uint32_t outer_reads, dynamic_reads, outer_jobs, dynamic_jobs;
} GbbStageSwingClockReport;
typedef int32_t (GBB_CALL *GbbBeginStageSwingClockFn)(const GbbSwingIsolationTarget*, uint32_t, float);
typedef void (GBB_CALL *GbbEndStageSwingClockFn)(GbbStageSwingClockReport*);
typedef void (GBB_CALL *GbbReleaseStageSwingClockFn)();
typedef int32_t (GBB_CALL *GbbBeginStageSwingResetFn)(const GbbSwingIsolationTarget* targets, uint32_t count);
typedef uint32_t (GBB_CALL *GbbEndStageSwingResetFn)();

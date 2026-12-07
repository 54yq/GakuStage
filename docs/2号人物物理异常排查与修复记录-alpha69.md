# GakuStage 2号人物（actorsAdded）物理扭曲冻结排查与修复记录（0.1.0-alpha.69）

## 1. 现象
- 舞台：`env_3d_live_jsna006-00-noon`（`roar-stage-performance.bundle`）。
- 1号人物（`slot 0`，原生摄影角色 `actorsAdded: false`）与 2号人物（`slot 1`，GakuActors 新增角色 `actorsAdded: true`）使用相同模型与动态骨骼参数（202 根 `ActorSwingDynamicBone`）。
- 1号人物物理正常；2号人物的头发/衣摆等动态骨骼出现明显扭曲，表现类似被施加了恒定外力后冻结在变形状态。

## 2. 排查与验证路径（供其他 Agent 复用）
1. **查看实时日志**：
   - 日志路径：`G:\Game\Normal\gakumas\GakuLoader\Logs\gakuloader.log`
2. **通过 `GakuAutoTools` 查询运行中舞台状态**：
   - 客户端源码：`G:\Game\Gakumas MMD\历史工作归档\03_功能构建与验证\GakuAutoTools\python\client.py`（`GakuAutoToolsClient`，默认 `http://127.0.0.1:17170`）
   - 关键诊断工具：
     - `stage.status`：确认 `presetCast`、`performers`、`actorPhysicsHandoff`、`actorRigMotions`、`performancePlacements`。
     - `stage.inspect_actor_parameters`：对比各槽位角色的 `rootWorldPosition`、`hipsWorldPosition` 与 `dynamicBoneSamples`。
     - `stage.swing_probe_start` / `stage.swing_probe_read` / `stage.swing_probe_stop`：必要时逐帧采集指定角色的 `ActorSwingDynamicBone` 受力与速度样本。

## 3. 根因定位
位置：`G:\Game\Gakumas MMD\历史工作归档\03_功能构建与验证\GakuStage\src\NativePerformance.hpp`（`ApplyPlacement` 与 `TickActors`）。

- 修复前，在 `ApplyPlacement(..., beforeSample = true)` 中：
  - 对 1号人物（`!actor->actorsAdded`）：非 `firstSample` 帧直接跳过，保持在连续舞台站位上。
  - 对 2号人物（`actor->actorsAdded`）：**每一帧**在 `Evaluate` 之前强制 `setPose(root, lease.position, lease.rotation)` 瞬移回摄影初始站位；`Evaluate` 之后在 `ApplyPlacement(..., beforeSample = false)` 又瞬移回舞台站位。
- 每帧重复在 `lease.position` 与舞台站位之间做固定方向的巨幅瞬移，导致 `ActorSwingDynamicBone` 每帧都吃到同方向的虚假位移/惯性脉冲，动态骨骼被持续拉向固定方向并呈现“冻结扭曲”状态。

## 4. 修复方式与版本迭代
1. **修改 `src/NativePerformance.hpp`（`ApplyPlacement`）**：
   - 统一跳过条件：`if (beforeSample && !firstSample) continue;`
   - 移除 `if (beforeSample && actor->actorsAdded) { ... setPose(root, lease.position, lease.rotation); continue; }`。
   - 效果：首次采样/跳转（`firstSample`）时直接在舞台站位完成姿态设置与 `ResetDynamicSkin`；正常播放帧中 2号人物与 1号人物一致，保持在舞台站位连续求解，不再每帧拉回摄影原点。
2. **版本迭代 `src/GakuStagePlugin.cpp`**：
   - `kPluginVersion`：`0.1.0-alpha.68` -> `0.1.0-alpha.69`。

## 5. 构建、备份与部署路径
- **构建脚本**：
  ```powershell
  powershell -ExecutionPolicy Bypass -File "G:\Game\Gakumas MMD\历史工作归档\03_功能构建与验证\GakuStage\build.ps1"
  ```
- **新版本产物**：
  `G:\Game\Gakumas MMD\历史工作归档\03_功能构建与验证\GakuStage\build\native\GakuStage.dll`（`0.1.0-alpha.69`）
- **安装前备份**：
  `G:\Game\Gakumas MMD\历史工作归档\01_安装与配置备份\GakuStage-alpha.69-安装前-20261203-003640-578\GakuStage.dll`
- **游戏插件目标位置**（需先退出游戏后覆盖）：
  `G:\Game\Normal\gakumas\GakuLoader\plugins\GakuStage.dll`

---

## 6. 后续迭代记录（alpha.70 -> alpha.71：接入 Motion 同款 GakuBurstBridge 方案）

### alpha.70
- 通过 `stage.swing_probe` 实测发现：`alpha.69` 消除每帧 `rootDelta` 瞬移后，`actorsAdded` 的 `cachedAnchor` 在切位/跳转后仍滞留在旧坐标。
- 修复：在 `PlacementLease` 记录 `lastPosition`，在发生 `discontinuity` 或单帧位移超过 `1.5m` 时重新触发 `ResetDynamicSkin()`，并将 `InitializeBoundActorPhysics` 移至 `ApplyPlacement(..., false, ...)` 之后。

### alpha.71（Motion 同款 `GakuBurstBridge` 姿态注入）
- 对比原生角色（1号人物）与 `actorsAdded`（2号人物）实测数据发现：
  - 两者 `deltaTime` 均为 `0.0`；
  - 原生角色拥有完整 `SwingPropertyTable`（`propertySource = ""`），`cachedAnchor` 稳定在局部空间；
  - `actorsAdded` 缺少 `SwingPropertyTable`（`native_property_table_uses_defaults`），且 `cachedAnchor` 发生大幅坐标漂移。
- 改造方案：
  - 新增 `src/StageMotionBridge.hpp`，复用 `GakuBurstBridge.dll`（`GbbApiV3`：`create_context` / `publish_context` / `clear_context`）。
  - 在 `NativePerformance::TickActors` 中对 `actorsAdded` 角色每帧采集 55 根 `HumanBodyBones`（`local` + `world`）并携带 `GBB_FRAME_INJECT | GBB_FRAME_NO_SCENE_FORCES` 注入，走与 `GakuMotion` 一致的物理桥接管线。
  - 在 `stage.status` 新增 `actorMotionBridge` 字段用于实时观测桥接状态（`idle` / `injecting_pending` / `injecting_matched`）。
- 产物与备份：
  - 产物：`G:\Game\Gakumas MMD\历史工作归档\03_功能构建与验证\GakuStage\build\native\GakuStage.dll`（`0.1.0-alpha.71`）
  - 备份：`G:\Game\Gakumas MMD\历史工作归档\01_安装与配置备份\GakuStage-alpha.71-安装前-20261203-013738-723\GakuStage.dll`

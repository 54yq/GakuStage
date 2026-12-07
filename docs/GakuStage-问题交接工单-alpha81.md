# GakuStage 问题交接工单（基于 v0.1.0-alpha.81）

> 生成时间：2026-12-03 02:54  
> 当前已部署版本：`GakuStage v0.1.0-alpha.81`  
> 游戏插件路径：`G:\Game\Normal\gakumas\GakuLoader\plugins\GakuStage.dll`  
> 源码根目录：`G:\Game\Gakumas MMD\历史工作归档\03_功能构建与验证\GakuStage`  
> 构建脚本：`G:\Game\Gakumas MMD\历史工作归档\03_功能构建与验证\GakuStage\build.ps1`  
> 实时诊断客户端：`G:\Game\Gakumas MMD\历史工作归档\03_功能构建与验证\GakuAutoTools\python\client.py`（`GakuAutoToolsClient`，`http://127.0.0.1:17170`）

---

## 一、实测基线与对照文件
- 摄影异常基线（初 Live `all001`）：`G:\Game\Gakumas MMD\历史工作归档\03_功能构建与验证\GakuStage\docs\all001-摄影异常基线-alpha73.json`
- 原 Live 抓取记录：`G:\Game\Gakumas MMD\历史工作归档\03_功能构建与验证\GakuStage\docs\all001-原Live基线.json`
- 2 号人物物理排查记录：`G:\Game\Gakumas MMD\历史工作归档\03_功能构建与验证\GakuStage\docs\2号人物物理异常排查与修复记录-alpha69.md`

### 原 Live vs 摄影（初 Live `env_3d_live_all001-00-noon`）1:1 实测数据
通过 `stage.inspect_live_scene` 实测：
- **原 Live（`Game3DManager`）**：
  - `camera`: `aspect=2.350061`, `pixelWidth=3840`, `pixelHeight=1634`, `physical=true`, `focalLength=150.0`, `fov=9.147842`, `proj0=5.31901`, `proj5=12.5`
  - `totalActiveLights=281`
  - `directionalLights`: **仅 1 盏**（`Directional Light`, `intensity=0.1`, `shadowStrength=0.6`）
- **摄影 `GakuStage`（`alpha.81`，`GakuStage Live Output`）**：
  - `camera`: `aspect=1.755027`, `pixelWidth=3840`, `pixelHeight=2188`, `cullingMask=104448`, `physical=false`, `focalLength=90.89`, `fov=15.04`, `proj0=3.223`, `proj5=5.657`
  - `totalActiveLights=282`
  - `directionalLights`: **2 盏**（多余一盏 `intensity=4.0, shadowStrength=1.0` + Live 控制的 `intensity=0.4, shadowStrength=0.4`）

---

## 二、待解决的问题清单（按优先级）

### P0-1：摄影场景多余的 `intensity = 4.0` `Directional Light` 未被成功禁用（导致灯光闪烁与过曝）
- **现象**：挂载初 Live 后，画面灯光持续闪烁、过曝。
- **实测证据**：`stage.inspect_live_scene` 返回 `totalActiveLights = 282`，`directionalLights` 有两盏同名 `"Directional Light"`，其中一盏为 `intensity = 4.0, shadowStrength = 1.0`。
- **已尝试但未生效**：`src/NativeDirectionalLighting.hpp` 中新增了 `SuppressOtherDirectionalLights()` 调用 `UnityEngine.Behaviour::set_enabled(false)`，但实测在 `alpha.81` 中该 `4.0` 平行光依然处于激活状态。
- **建议排查**：
  1. 检查 `il.InvokeSetter(setEnabled, ...)` 是否调用失败，或该平行光所在的 `GameObject` 归属场景（`ownerScene` vs `stageScene`）；
  2. 检查摄影场景自身的脚本是否在 `LateUpdate` 之后每帧重新启用了该灯；
  3. 可直接压制其 `set_intensity(0.0f)` + `set_shadows(0)` 或在渲染前回调中压制，并在卸载时恢复。
- **验收标准**：`stage.inspect_live_scene` 返回的 `directionalLights` 仅剩 **1 盏**（且 `totalActiveLights` 从 `282` 降至 `281`）。

### P0-2：镜头倍率与景深（DOF）仍与原 Live 存在偏差
- **现象**：开启“沿用原 Live 镜头倍率”和景深后，放大倍率与虚化效果仍与原 Live 不一致。
- **实测证据**：
  - 原 Live 相机为 `physical: true`，直接渲染 `2.35:1`（`3840x1634`）；
  - 摄影相机 `GakuStage Live Output` 实测 `physical: false`（`alpha.81` 中 `set_usePhysicalProperties(true)` 未生效或被 `CinemachineBrain` 覆写），`focalLength` 虽已同步为实时值（如 `90.89mm`），但 `aspect` 仍为 `1.755`（UI 覆盖黑边而非原生 film gate）。
- **相关代码**：
  - `src/NativePerformance.hpp`（`UpdatePresetProjection`、`ApplyFilmGate`）
  - `src/StageLensProjection.hpp`
  - `src/NativeFocusVolume.hpp`
- **验收标准**：与原 Live 同一时间点对比，`camera.physical`、`focalLength`、`proj0`/`proj5` 以及 DOF 虚化范围一致。

### P0-3：2 号人物（`GakuActors` 新增角色，`actorsAdded: true`）物理扭曲冻结
- **现象**：1 号人物（原生摄影角色）物理正常；2 号人物头发/衣摆物理出现明显扭曲，像被施加恒定外力后冻结。
- **实测证据（`stage.swing_probe`）**：
  - 原生角色：`propertySource = ""`（已绑定原生 `SwingPropertyTable`，`windPower = 0.5`），`cachedAnchor` 稳定在局部空间（`[-0.106, 0.022, -0.013]`）；
  - `actorsAdded` 角色：`propertySource = "native_property_table_uses_defaults"`，`cachedAnchor` 发生严重坐标漂移（`Z = 14.33m` / `5.74m`）。
- **已改动**：
  - `alpha.69`：移除了 `NativePerformance.hpp` 中 `ApplyPlacement` 每帧把 `actorsAdded` 拉回 `lease.position` 的逻辑；
  - `alpha.70`：在 `discontinuity` / 大幅瞬移（`> 1.5m`）后于 `ApplyPlacement` 之后调用 `ResetDynamicSkin()`；
  - `alpha.71`：新增 `src/StageMotionBridge.hpp`，接入 `GakuBurstBridge.dll`（`GbbApiV3`）向 `actorsAdded` 注入 55 根 `HumanBodyBones`（`GBB_FRAME_INJECT | GBB_FRAME_NO_SCENE_FORCES`），并在 `stage.status` 暴露 `actorMotionBridge`。
- **待验证与完善**：在游戏里同时绑定 2 号人物后，通过 `stage.status` 检查 `actorMotionBridge` 是否达到 `injecting_matched`，并用 `stage.swing_probe` 确认 `cachedAnchor` 不再漂移；若仍未匹配，需对照 `GakuMotion` 的 `GkBurstBridgeMultiClient.hpp` 补齐 `GakuBurstBridge` 绑定条件或为 `actorsAdded` 补齐原生 `SwingPropertyTable`。

### P1-1：初 Live（`all001`）没有表情导入
- **现象**：初 Live 播放时角色全程无面部表情变化。
- **实测证据（`stage.face_probe`）**：30 帧采样 `evaluationChanges = 0`, `evaluationMaxDelta = 0.0`, `photographyChanges = 0`（**不是**摄影覆写，而是 `PlayableDirector.Evaluate()` 压根未写入 BlendShape）。
- **原因**：`tools/build_native_live_batch.py` 仅筛选了 `Actor_\d{2}` 身体轨（`mot_live_chr_cmmn_all-001_00_in` 为全员通用身体动作），未导出并绑定独立的 Facial / LipSync 轨道到 `CampusActorController._facial`。
- **验收标准**：初 Live 播放时 `stage.face_probe` 的 `evaluationChanges > 0` 且角色面部表情正常播放。

### P1-2：观众全部为 T-Pose（无挥荧光棒动画）
- **现象**：带观众的 Live 舞台在摄影中所有观众呈 T-Pose。
- **已查明**：
  - `tln_live_all-001-stage-performance.bundle` 中包含 `AudiencePenlight`、`Crowd`、`Mob` 三个 `PlayableDirector`；
  - `alpha.78` 已在 `src/RoarTimeline.hpp` 中将这三个导演加入 `audienceDirectors` 同步 `Bind`/`Seek`/`Reset`，但观众仍为 T-Pose；
  - 根因：这三个导演的轨道缺少原生 Live 管理器（`LiveStageManager` / 观众池控制器）将舞台中的观众实例跨场景绑定到轨道上（类似 `NativeStageEquipment` 对 `LiveEquipmentReceiver` 的绑定）。
- **验收标准**：初 Live 播放时观众正常挥舞荧光棒，不再呈 T-Pose。

### P1-3：摄影中缺少原 Live 的部分场景组件/向下打光（光束/特效层）
- **现象**：原 Live 中往下打下来的光束、部分场景特效组件在摄影视角中未显示。
- **已加探针**：`alpha.77` 已在 `stage.inspect_live_scene` 中加入 `camera.cullingMask` 输出（摄影当前为 `104448`，即仅 Layer 12/13/15/16）。
- **建议排查**：在原 Live 下调用 `stage.inspect_live_scene` 对比 `cullingMask`，将原 Live 启用但摄影缺失的 Layer（及 URP `RendererIndex` / `VolumeLayerMask`）同步到 `StageOutputCamera`。

### P2-1：17 个 Live 缺少 `directionalLight.cues`
- **现象**：55 个 `.performance.json` 中有 17 个 `directionalLight` 为空（如 `all005`, `all006`, `all008`, `all010`, `all014`, `all017`, `all019`, `fktn002`, `fktn004`, `hmsz001` 等）。
- **已改动**：已放宽 `tools/prepare_roar_timeline.py` 第 147-154 行的主方向光匹配逻辑，**但尚未重跑批量导出脚本**生成新的 `.performance.json`。

---

## 三、本轮已修改文件索引
1. `src/NativeDirectionalLighting.hpp`（blend 平滑插值、gap 保持、尝试禁用多余平行光）
2. `src/NativePerformance.hpp`（`actorsAdded` 连续站位、大幅瞬移重置、接入 `StageMotionBridge`、同步 `focalLength`）
3. `src/StageMotionBridge.hpp`（新增：`GakuBurstBridge` v3 多槽位姿态注入）
4. `src/NativeActorProps.hpp`（移除 `isAdaptScale: 1` 硬拒绝，补全 `RightHand1_I`）
5. `src/RoarTimeline.hpp`（接入 `AudiencePenlight`、`Crowd`、`Mob` 导演驱动）
6. `src/GakuStagePlugin.cpp`（版本 `0.1.0-alpha.81`、新增 `stage.inspect_live_scene`、`actorMotionBridge` 状态）
7. `tools/prepare_roar_timeline.py`（放宽主方向光名称匹配）

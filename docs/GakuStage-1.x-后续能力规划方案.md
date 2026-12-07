# GakuStage 1.x 后续能力规划方案

> 本文档记录本次 **1.0 版本暂不放出** 的 8 项高级舞台控制板块，明确每一项的预期功能、Unity 侧实现思路、RPC 协议扩展与 UI 收纳位置，供后续逐项独立迭代实现。

---

## 版本号协作约定

- 后端版本号位于 `src/GakuStagePlugin.cpp`（当前为 `kPluginVersion = "1.0.2"`），前端顶栏位于 `frontend/index.html`（已同步为 `v1.0.2`）。
- 建议后续在 `stage.status` 响应中透出 `pluginVersion` 字段，前端自动读取展示，避免多 Agent 并行协作时前后端版本号脱节。

---

## 8 项待实现板块的预期技术方案

### 1. 灯光逐项精调（单灯控制与曝光）
- **预期功能**：支持查看当前舞台已挂载的灯光列表，对单灯独立调整开关、颜色（RGB）、光强、照射范围、旋转方向；支持独立调节摄影曝光与后处理强度。
- **后端方案**：在 `NativeDirectionalLighting` / `StageCameraSpotlights` 基础上建立稳定的 `LightHandle` 索引表（按对象路径 + 实例 ID 绑定），每帧在原生灯光轨道求值之后叠加用户的 Override 差值（支持一键恢复原生轨道）。
- **RPC 扩展**：`stage.lighting.list`、`stage.lighting.override { id, enabled, color, intensity, range, euler }`、`stage.lighting.reset`。
- **UI 收纳位置**：控制台「3. 灯光与舞台环境」内部新增可折叠子区「单灯精调」。

### 2. 舞台设备与机关精调
- **预期功能**：对舞台升降台、开合门、旋转台、移动灯架等机关进行逐项启停、手动进度/开合度覆盖与运动曲线速度缩放。
- **后端方案**：复用 `NativeStageEquipment` 探测到的设备节点，为每个设备记录原始 `Playable` / `Animator` 绑定；手动接管时暂停该设备的原生轨道写入，改由用户目标值插值驱动。
- **RPC 扩展**：`stage.equipment.list`、`stage.equipment.set { id, mode: 'native'|'manual', progress, speed }`。
- **UI 收纳位置**：控制台「3. 灯光与舞台环境」下独立子折叠「舞台设备与机关」。

### 3. 特效逐项控制（粒子 / 烟雾 / 火花 / 飘带）
- **预期功能**：枚举当前舞台的 `ParticleSystem` 与特效节点，支持逐项开关、发射倍率（Emission Scale）、播放倍速以及手动触发一次（Burst）。
- **后端方案**：扫描挂载舞台根节点下的 `ParticleSystem` 树，按命名归类（烟雾/火花/彩带/光点）；通过 IL2CPP 调用 `ParticleSystem.Play/Stop/Clear` 与 `main.simulationSpeed` / `emission.rateOverTimeMultiplier`。
- **RPC 扩展**：`stage.vfx.list`、`stage.vfx.set { id, enabled, rateScale, speed }`、`stage.vfx.trigger { id }`。
- **UI 收纳位置**：控制台「3. 灯光与舞台环境」下子折叠「舞台特效精调」。

### 4. 环境与后处理参数（天空盒 / 雾 / 环境光 / 反射）
- **预期功能**：独立覆盖 `RenderSettings` 中的环境光颜色与强度、距离雾/球形雾的颜色与浓度、天空盒旋转角度与曝光，以及后处理（Bloom / 色调映射）开关。
- **后端方案**：在 `NativeStageSky` 与 `NativeStageFog` 基础上缓存舞台初始 `RenderSettings` 快照，支持在原生环境轨道求值后施加用户覆盖层，卸载舞台时无损还原。
- **RPC 扩展**：`stage.env.get`、`stage.env.set { ambientColor, ambientIntensity, fogColor, fogDensity, skyRotation, skyExposure }`。
- **UI 收纳位置**：控制台「3. 灯光与舞台环境」下子折叠「环境与天空参数」。

### 5. 投影与屏幕画面编辑（Gobo 投影 / LED 大屏）
- **预期功能**：支持调整 Gobo 图案投影的亮度与旋转速度；支持对舞台 LED 实体屏幕切换输入源（原生副相机 / 原生背景视频 / 自定义本地图片或视频）、调节亮度与播放时间偏移。
- **后端方案**：在 `NativeBackgroundCanvas` / `NativeBackgroundMovies` / `NativeMonitorProbe` 中暴露各屏幕材质槽（`_MainTex` / `_EmissionColor`），支持加载本地图片纹理替换并记录原始纹理以便还原。
- **RPC 扩展**：`stage.screens.list`、`stage.screens.set { id, source, brightness, timeOffset }`。
- **UI 收纳位置**：控制台「4. 音频与演出叠层」或新增「屏幕与投影」子折叠。

### 6. 舞台整体位姿与站位预览
- **预期功能**：对整个挂载舞台进行全局位移（X/Y/Z）、水平旋转（Yaw）、整体缩放与地面基准高度微调，并提供角色站位与舞台地面的对齐辅助。
- **后端方案**：操作已挂载舞台根 `GameObject` 的 `Transform`（记录初始世界变换），与角色站位坐标系联动偏移，确保旋转或平移舞台时角色与预设镜头同步保持相对关系。
- **RPC 扩展**：`stage.transform.get`、`stage.transform.set { x, y, z, yaw, scale, reset }`。
- **UI 收纳位置**：控制台「1. 演出与站位」底部子折叠「舞台整体位姿」。

### 7. 材质与舞台物件编辑（逐物件显隐 / 材质覆盖）
- **预期功能**：提供类似场景树/资产列表的舞台物件清单，支持按组或逐个隐藏/显示物件，以及调节主色、自发光强度与透明度。
- **后端方案**：遍历挂载舞台的 `Renderer` 节点，按层级路径分组缓存原始 `activeSelf` 与材质属性块（`MaterialPropertyBlock`，避免污染共享材质球），支持一键还原。
- **RPC 扩展**：`stage.objects.list`、`stage.objects.set { id, active, color, emission, alpha }`。
- **UI 收纳位置**：控制台底部「高级 · 舞台物件与材质」（与「高级 · 原生轨道检查器」并列，默认折叠）。

### 8. 角色受光、接触阴影与预设外力场
- **预期功能**：独立调节角色层受光权重（环境光/主光占比）、脚底接触阴影浓度、遮挡剔除范围；并支持读取或手动微调风场/外力（影响裙摆、头发物理）。
- **后端方案**：结合 `PhotographyLighting`、`StageCasterAudit` 与 `GakuBurstBridge` 物理接口，在角色渲染与 Swing 物理步进阶段注入独立的受光系数和风场向量（方向、强度、阵风频率）。
- **RPC 扩展**：`stage.actorLighting.set { ambientScale, shadowStrength, windDir, windStrength }`。
- **UI 收纳位置**：控制台「1. 演出与站位」的「人物表现微调」子折叠内。

---

## 推荐实现优先级
1. **第一批（高频实用）**：#6 舞台整体位姿 → #4 环境与天空参数 → #1 灯光逐项精调
2. **第二批（进阶表现）**：#5 屏幕与投影编辑 → #8 角色受光与外力场
3. **第三批（重度定制）**：#2 设备与机关 → #3 特效逐项控制 → #7 材质与物件编辑

---

## 1.0 已知问题与优先修复计划

在推进上述 1.x 新能力前，优先处理以下 3 项 1.0 已知问题：

1. **《我要说了哦。》Live 演出后半段调教**：补齐并细化该曲目后半段的演出轨道与表现调教。
2. **部分场景灯光异常修复**：逐一排查个别舞台场景灯光强度、方向或归属与原 Live 存在偏差的问题。
3. **性能优化**：降低复杂多轨道舞台在实时求值与高频渲染下的性能开销，提升整体帧率稳定性。

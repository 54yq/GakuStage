# 《Roar》原生 Live 与 Stage 摄影对照

对象为十王星南 #006 的白天舞台 `env_3d_live_jsna006-00-noon`、原生主时间轴 `tln_live_jsna-006` 和游戏实装 Stage alpha.28。实装 DLL 和时间轴包已分别与工作区构建核对 SHA-256。静态包对照、摄影实机采样、原生 Live 画面分开记录。游戏配置未改动。

## 全部子时间轴

轨道数包括组轨、子轨和标记轨。实装列只统计当前包中启用的导演轨。保留资源和运行时画面分开验收。

| 原生导演轨 | 原生轨 / 片段 | Stage 轨 / 片段 | 摄影差异及所需适配 |
| --- | ---: | ---: | --- |
| Actor | 4 / 39 | 4 / 39 | 原动作、角色槽和站位可绑定摄影角色。角色附属挂点、专用道具和外力需要另行核对。 |
| Camera | 77 / 148 | 77 / 148 | 74 个切点、镜头动画和原生对焦目标已保留。摄影机姿态回读成功，景深写入未确认。 |
| Audio | 3 / 1 | 0 / 0 | 同版本 BGM 用 Stage 独立播放器接入，可静音。原生 Audio Director、Voice 空轨及游戏音频链保留在原包。 |
| Light | 88 / 1254 | 88 / 1254 | 灯、Volume、雾、景深等轨均在包内。角色专用渲染链和灯光画面逐项验收。 |
| EquipmentController | 208 / 3769 | 208 / 3769 | 设备和方向灯轨已接入。逐设备扫实际目标与属性值，核对动画、颜色与投影。 |
| Effect | 60 / 96 | 60 / 96 | 原特效轨已接入。与原生同帧核对粒子、体积光与显示层。 |
| Gobo | 65 / 325 | 65 / 325 | 原图案投影轨已接入。校验实际接收面和有效投影。 |
| Monitor | 37 / 1188 | 0 / 0 | 整组导演轨停用。包含视频、三路目标图像和五组 UV 动画。独立副相机与材质出口待接。 |
| Environment | 2 / 1 | 2 / 1 | 可移动骰子的环境动画保留。舞台几何由独立环境包装入。 |
| Mob | 1 / 0 | 0 / 0 | 本曲清单无观众片段。 |
| Subtitle | 2 / 1 | 0 / 0 | 原生歌词未接入摄影。 |
| Other | 47 / 60 | 41 / 60 | 现名 PropPresentation，保留 Deco、CRI、dice 和标记。移出的六条轨属于 Actor 分组，虽无片段，仍有原生角色附属控制需要核对。 |
| Titan | 12 / 8 | 0 / 0 | 原生活动交互层未接入摄影。 |

当前预设显式配置 134.733 秒演出边界、2 个角色槽、74 个镜头、8 段 CRI 片源、歌曲、黑色清屏和摄影投影开关。时间轴包的依赖清单共 14 项。完整原始清单和实装逐项对照见文末，可按资产和轨道 ID 追溯。依赖包中的模型、纹理和 Shader 已区分统计与专项展开，尚未逐个对照运行时实例。

## 需优先处理的五条渲染链路

| 链路 | 原生和实装证据 | 需要的适配与验收 |
| --- | --- | --- |
| 人物投影 | 原生源有 VLActorShadow 配置，四个地面 `Geo_floor0–3` 的接收与投射标记均开启。alpha.28 摄影读到投影开启、角色阴影 Feature 已注册、Pass 支持、阴影图句柄存在、强度为 1。 | 对同一摄影相机的渲染帧，采样摄影角色的 SkinnedMeshRenderer 层和 bounds、ActorShadowPass 的过滤层和最终 DrawShadow 是否执行，再核对地面材质是否使用人物阴影结果。若投射角色被过滤，适配角色注册、层或 bounds。若阴影图有角色且地面仍无影，追接收侧 Pass 和常量。 |
| 舞台实体屏幕 | 原生 `Monitor` 相机的 culling mask 为 1048576（第 20 层）、depth 为 -100，目标为名叫 Monitor 的 768×768 RenderTexture。它关联 `CanvasRenderTexture` 与 index 0 的 `CanvasRenderTextureImage`。`Geo_monitor0` 使用 `Environment/CanvasMonitor`，Performance Pass 含 `CanvasRenderTexture0_TexelSize`。Stage 包中引用仍在，Camera 和 Monitor 导演均禁用。 | 复用原相机的离屏目标和第 20 层，绑定视频、三路目标图像到当前角色、恢复五组 UV，核对相机输出和材质采样指向同一个 RT。副相机仅在摄影的 Stage 会话中渲染到独立目标，卸载时释放。 |
| CRI 视频和人物合成 | `CampusLiveTimelineController` 同时引用 `Background`、`Overlay`、Monitor 视频播放器与 8 个 CRI 播放器。CRI 绑定的是背景 Canvas 的子图像。原生 00:51 视频在人物后方。Stage 51.59 秒视频覆盖人物与部分控件。 | 单独适配背景 Canvas 的相机与合成次序。原生序列化里 Background 的相机引用为空，原生运行时如何赋值仍需捕捉。通过 48.70 秒前、片段内、52.75 秒后和回拖的截图验证人物、地面和 UI 层级。背景视频继续独立于实体屏幕。 |
| 骰子与发光道具 | 运动、显隐、Deco 体积灯与发光材质是四条链。道具模型中 `m_live_jsna006_00_emi04` 绑定 19 个骰子 Renderer 条目，`m_live_jsna006_00_emi01` 绑定 `Geo_light`。两者都用 `Environment/CanvasEmission`，序列化 `_EmissionColor` 已为 (2,2,2,1)。原生开场花纹明显发光。 | 核对发光对象是否活跃、材质实际纹理和属性块、Performance Pass、HDR 和 Bloom。同帧记录灯体、骰面和大屏，单独改一条链路。按原材质和同帧运行时读数确定参数。实体屏幕和骰子的 Shader 已确认不同，还需验证是否共享运行时纹理。 |
| 镜头与景深 | 摄影 51.59 秒对焦纵深回读约 9.35 米，状态为 `no_stage_dof_parameter`。原生景深片段的光圈和虚化参数已随轨打入。 | 定位实际接收焦平面的 Volume 实例或渲染参数。近景、全身与无人物预设镜头各取同一时间点，验证原生焦点、光圈和虚化效果。 |

现有 Motion 人物阴影探针的采样门槛要求 Motion 正在驱动目标人物且已采集绑姿。Stage 当前自己绑定角色，直接使用原探针可能拿不到记录。后续应增加只读的 Stage 角色入口，并以摄影相机、阴影 Pass 和同一帧为采样范围。该限制来自现有源码，尚未据此推断原生渲染是否排除了角色。

## 证据与复用

- `build/roar-performance/native-stage-inventory.json` 保存原生轨、片段、标记、绑定及环境组件。
- `build/roar-performance/installed-stage-comparison.json` 保存实际安装文件哈希、各轨道差异、屏幕组件、1322 个环境 Renderer 的层与阴影标记、道具材质及所用 Shader Pass。
- `tools/compare_native_stage.py` 接受原生时间轴、实装包、环境包、预设、模型和 Shader 包，其他舞台可用相同入口生成差异。导演轨改名通过 `--alias Native=Stage` 传入。
- 实机录取在 `历史工作归档/02_Live研究与测试/镜头焦点与渲染/Roar-Stage-alpha28-原生对照`。原生开场见 `native-controls.png`，原生 00:51 见 `native-cut-08.png`，Stage 51.59 秒见 `01-stage-51.59.png`。两张 51 秒画面未对齐到同一帧，用于验证合成层级。

## 顶光与人物投影复查

在 alpha.29 的 12.08 秒摄影会话读到七组轨都开启、屏蔽位为 0、舞台灯效保护关闭、角色阴影 Pass 强度为 1。MCP 当前状态仅提供轨组、渲染通道和阴影图的读数，还没有逐灯最终值。

- `Light / Campus Light Track (4)` 通过 `CampusLightAnchor` 绑定到真实聚光灯 `LightShaft`。其序列化软阴影强度为 1。开场和中段的可见光束还需核对体积光组件及灯具的运行时参数。
- `EquipmentController / Live Equipment Directional Light Track` 保留 118 个片段，经 `EquipmentValue Y00` 关联原生设备系统。目标组件 `LiveDirectionalLight` 保存对 Unity `Directional Light` 的引用。两版包的灯在序列化状态下都开启软阴影模式，阴影强度初值为 0。
- 12.08 秒方向灯片段的原生强度为 0，55.2 秒片段的强度为 0.4、俯角 40°。这是原始控制输入，需在摄影的渲染帧核对实际灯光输出。
- `Light / Cut` 在 12.08 和 55.2 秒均带有有效的 `VLActorShadow` 方向及强度覆盖。原生人物投影有独立控制数据。可见体积光、真实灯输出与角色投影应在同一个镜头、同一个时刻对照。

先读取 `Y00`、方向灯和 `LightShaft` 最终的启用状态、强度、方向、投影强度及灯与目标的层，区分设备数据已经求值与灯组件已经消费。再对照角色阴影的投射与接收。摄影外部光隔离仍沿用独立开关。

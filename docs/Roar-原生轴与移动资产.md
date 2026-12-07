# 《Roar》原生轴与移动资产

## 可复用的导入清单

用 `tools/prepare_roar_timeline.py` 生成 `build/roar-performance/native-import-report.json`。清单保留 MasterTimeline 的时间映射、所有子 Director、完整子轨路径、绑定、片段、标记和无限动画。运行时预设从同一份资产读取。

- `equipmentBindings` 从原轨输出追到 EquipmentValue 的 ID 位图，再追到接收器里的实际灯具。当前有 88 条绑定输出，其中普通设备灯 72 条、激光 15 条、方向光 1 条。15 条激光输出覆盖原包的全部 14 个激光器。原包有些位图位置未配置设备，包括 N_all 中的 222、223，清单保留这些位置。
- `actorProps` 从原 Live 控制器的角色位和 prefab 引用开始，解析对应动作定义、动画片段、挂点、约束类型及属性路径。《Roar》角色位 1 的手机有 35 段源动作，使用 `LeftHand1_I` 和 `Reference1_I`，同时包含两级零件旋转和源约束权重。
- `actorSweat` 来自 `Other/Actor` 的无限动画，原来绑定虚拟角色的 `_sweatWeight`。已单独导出 8 个原始关键帧。该分支其他 4 条 AnimationTrack 没有目标和片段。

## 摄影运行时

| 来源 | 接入方式 | 确认项 |
| --- | --- | --- |
| 原生设备轨 | 在建立图前绑定当前舞台场景的原生接收器和 EquipmentValue。手动更新模式下触发设备 Director 的播放生命周期，时间仍由 Stage 推进 | MCP 读取 `equipmentReceiverBound`、`equipmentBindingCount`、`activeLaserLengths`，并逐帧对照交叉射线 |
| 原生灯光与环境 | Stage 控制台为主光、灯具直射光、激光、体积光束、光晕、贴花投光和舞台雾提供独立开关，组内沿用原生着色和轨道 | 对照遥摄镜头的地面阴影、灯束、灯具亮度、实体屏幕及背景视频 |
| 角色道具 | 在 Stage 场景内生成道具实例，按原动作片段时间采样模型曲线，约束指向已选摄影角色的原挂点。独立实例用同一原生约束的 LateUpdate 模式计算。取消选人、关闭道具、退摄影或卸载时回收实例 | 对比手机从参考挂点移到手上的帧，拖过片段边界后再倒拖，切换演员、关闭道具和卸载后确认无残留 |
| 角色出汗 | 用原生出汗参数接口写入原曲线，交还角色时恢复先前权重 | 在 86.57 秒、94.13 秒前后拖动对照，退摄影后复查 |

原包灯具材质发光随原设备输出保留。逐灯编辑、独立材质发光开关、观众、字幕、Titan 互动轨和未识别的角色外力仍需接入。清单记录了这些 Director 和源资产，供后续舞台复用。

当前候选为 alpha.32。已通过构建和静态资产对账。手机的挂点、灯束的原样渲染及卸载恢复仍需在安装后用 MCP 验收。

## alpha.35 主时间轴和其余演出轨

原生 MasterTimeline 上有 128 BPM 的 CampusBpmTimelineTrack、284 个 BPM 标记，以及指向 Light、EquipmentController 和 Gobo 的各一条原生控制轨。设备灯 3435 段、激光 216 段均带启用 BPM 的参数。alpha.33 只运行子 Director，主轴的 BPM 轨整组停用。绑定灯具和能读取某帧强度不能证明节拍相位持续变化。

alpha.35 的摄影包保留上述五条主轴分支及其原生引用。Stage 将同一个播放时间交给主轴，由原生控制轨驱动灯光、设备和 Gobo。这三组保留独立开关，切换后重建主图，已由主轴驱动的子图由主轴求值。MCP 的 `nativeLightingClock` 和三路 `*DirectorTime` 用于验证运行时路径和子轴时间。应在同一原生镜头连续取帧确认灯具亮灭、颜色、激光相位和音轨一致，并检查暂停、倒拖和重新启用。

| 原生轨道 | alpha.35 处理 |
| --- | --- |
| BPM、BPM Marker、Light、EquipmentController、Gobo | 原生主轴控制 |
| Actor、Camera | Stage 使用原动作和镜头，摄影角色和相机走既有适配 |
| Audio | 原演出音乐同步播放，原 Voice 轨无片段 |
| Effect、Monitor、Environment | 保留原生 Director 和实际绑定 |
| Other | 保留道具、CRI 和骰子轨。角色出汗曲线经原参数接入，其余四条角色辅助动画轨无目标与片段 |
| Titan | 保留原生 Titan 主子轴，拍摄时绑定原 Overlay 画布 |
| Subtitle | 读取原字幕资产的 63 条时间控制，Stage 画布及控制台显示 |
| Mob | 此曲只有切镜标记，无观众片段 |

包生成器验证原生 BPM 片段和标记、裁剪后的主轴引用、启用 Director 集合及全套依赖。DLL、面板和演出包都已构建，面板集成测试覆盖 Titan 及歌词开关。alpha.35 尚未安装。当前 alpha.33 已读到手机资源就绪但道具采样报失败，人物手持效果仍不能算通过。

alpha.46 的摄影记录中，已选角色位 1 且手机资源就绪，手机运行失败计数为 1，成功采样计数为 0。该版只在角色层级中搜索同名挂点，并将一次失败锁定在该角色上。另一个独立问题是手机网格 `Geo_Jsnasmartphone` 位于第 0 层，摄影相机掩码 104448 排除了它。手机 prefab 根的原生第 12 层在同一掩码内。

alpha.47 优先通过选中人物的原生骨骼映射解析 `LeftHand1_I` 和 `Reference1_I`，将摄影相机排除的道具网格放到 prefab 根的原生可见层。失败只锁定到当前动作片段，下一片段可以重绑。新增 `actorPropsStatus` 区分实例化、渲染层、骨骼绑定、采样和约束计算失败。手机是否随手正确出现仍需安装后实拍。

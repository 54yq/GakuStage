# 《Roar》原始与实装轨道清单

对照版本为 GakuStage alpha.35。实装侧从游戏目录重新解析。启用表示包中 Director 可运行，摄影画面及交互仍待本版实机验收。

- 原始文件为 `tln_live_jsna-006.bundle`，SHA-256 为 `d999728987d4f5afeec036ece5cfa118140ca2dc87c234ef2750a28cafc5a4ae`。
- 实装文件为 `roar-stage-performance.bundle`，SHA-256 为 `dfac4f9ebbdb8a37ae9d95a87d2119436dfb3972751f73a217019c9b2376522b`。
- 原始 18 个 Director，共 647 条轨、6930 个片段、1682 个标记。轨数包含组轨和标记轨。
- 实装启用 15 个 Director，共 625 条轨、6918 个片段、1460 个标记。另有 6 条轨保留在停用 Director 内。
- 表中的源 PathID 能定位同名轨。无限动画单列，因为 Unity 的无限动画不计入普通片段数。

## Director 总表

| 源 Director | 原轨 / 片段 / 标记 | 实装启用轨 / 片段 / 标记 | 接入方式 |
| --- | --- | --- | --- |
| MasterTimeline | 16 / 14 / 358 | 6 / 4 / 358 | 原生 BPM、节拍标记及灯光、设备、Gobo 控制。其余原生路由见逐轨表 |
| Actor | 4 / 39 / 110 | 4 / 39 / 110 | 原生角色位 1、角色位 2 和站位轴。由 Stage 在摄影中绑定人物 |
| Camera | 77 / 148 / 74 | 77 / 148 / 74 | 原生镜头片段、位置和焦距。Stage 接管摄影相机 |
| Audio | 3 / 1 / 74 | 停用 | Stage 独立播放器使用原演出音源，Voice 为空 |
| Light | 88 / 1254 / 358 | 88 / 1254 / 358 | 原生灯光、后处理、雾和节拍标记 |
| EquipmentController | 208 / 3769 / 74 | 208 / 3769 / 74 | 原生设备接收器驱动灯具、激光与方向灯 |
| Effect | 60 / 96 / 74 | 60 / 96 / 74 | 原生特效轨，含地面烟雾与粒子 |
| Gobo | 65 / 325 / 74 | 65 / 325 / 74 | 原生图案投影与光束 |
| Monitor | 37 / 1188 / 74 | 37 / 1188 / 74 | 原生实体屏灯片、视频、纹理与 UV 动画 |
| Environment | 2 / 1 / 74 | 2 / 1 / 74 | 环境及活动骰子 |
| Other | 47 / 60 / 116 | 41 / 60 / 116 | 实装改名 PropPresentation，保留装饰、CRI、骰子与标记，出汗曲线独立适配 |
| Subtitle | 2 / 1 / 74 | 停用 | 从源字幕资产读取 63 段时间，在 Stage 画布和控制台显示 |
| Titan | 12 / 8 / 74 | 12 / 8 / 74 | 原生叠层父轴，驱动点击、三角和圆环 |
| ttn_live_jsna-006_01 | 7 / 7 / 0 | 7 / 7 / 0 | Titan 点击子轴 |
| ttn_live_jsna-006_02 | 13 / 13 / 0 | 13 / 13 / 0 | Titan 三角子轴 |
| ttn_live_jsna_006_03 | 3 / 4 / 0 | 3 / 4 / 0 | Titan 圆环子轴之一 |
| ttn_live_jsna-006_04 | 2 / 2 / 0 | 2 / 2 / 0 | Titan 圆环子轴之一 |
| Mob | 1 / 0 / 74 | 停用 | 只有切镜标记，源包没有观众素材片段 |

## 原生 CRI 背景片段

| 片源 | 演出开始秒 | 演出结束秒 | 片内入点秒 | 资源 ID |
| --- | --- | --- | --- | --- |
| mov_live_jsna-006_00.usm | 9.667 | 31.733 | 0.000 | 22631 |
| mov_live_jsna-006_01.usm | 37.800 | 39.700 | 0.000 | 22634 |
| mov_live_jsna-006_02.usm | 48.700 | 52.750 | 0.000 | 22614 |
| mov_live_jsna-006_03.usm | 60.300 | 62.183 | 0.000 | 22579 |
| mov_live_jsna-006_04.usm | 71.100 | 86.550 | 0.000 | 22651 |
| mov_live_jsna-006_05.usm | 94.133 | 101.100 | 0.000 | 22622 |
| mov_live_jsna-006_06.usm | 104.333 | 105.300 | 0.000 | 22619 |
| mov_live_jsna-006_07.usm | 116.567 | 124.067 | 0.000 | 22642 |

背景画布的距离另由 Other / CRI / Animation Track 的无限动画驱动。Monitor 视频与实体屏轨独立运行。

## 解析过的文件

原生主时间轴、环境包及以下 14 个依赖包。视频片源还核对了上表的本机 CRI 资源。

- `tln_live_jsna-006.bundle`
- `env_3d_live_jsna006-00-noon.bundle`
- `shader.bundle`
- `fbx_mdl_env_cmn-parts_live-equipment-09.bundle`
- `fbx_mdl_env_cmn-parts_live-equipment-02.bundle`
- `fbx_mdl_env_cmn-parts_live-stagesystem-00.bundle`
- `fbx_mdl_env_cmn-parts_live-equipment-00.bundle`
- `fbx_mdl_env_cmn-parts_live-truss-00.bundle`
- `fbx_mdl_env_cmn-parts_live-equipment-01.bundle`
- `sud_music_live_jsna-006-jsna_true-001.bundle`
- `eff_cav_mov_jsna-006.bundle`
- `mog_live_chr_jsna_jsna-006_00_in.bundle`
- `mot_live_jsna-006_in_layout.bundle`
- `fbx_mdl_env_cmn-parts_live-jsna006-00.bundle`
- `mog_live_chr_jsna_jsna-006_01_in.bundle`
- `mdl_prp_jsnasmartphone-env-00_jsnasmartphone.bundle`

## Stage 新增适配

- 手机来自角色位 1 的原动作约束。35 段源动作使用 LeftHand1_I、Reference1_I 两个绑定点，旧装版本的采样仍报过失败，本版尚未确认手持效果。
- 歌词的 63 条时间段来自 CampusSubTitleTimelineAsset 引用的原 SRTSubtitle。
- 角色的出汗曲线从 Other / Actor 的 Recorded (8) 提取了 8 个关键帧。
- 灯具编号和实际接收对象的完整映射见原生导入报告。设备轨共 88 个绑定输出，其中 72 个普通灯具、15 个激光和 1 个方向灯。

## 逐轨清单

### MasterTimeline

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| BPM | CampusBpmTimelineTrack | 9557 | — | 1 | 0 | — | 原生主轴 |
| BPM Marker | CampusBpmMarkerTrack | 9565 | — | 0 | 284 | — | 原生主轴 |
| Actor | CampusDirectorControlTrack | 9554 | — → 已裁剪 | 1 | 0 | — | 由 Stage 绑定并驱动角色轴 |
| Camera | CampusDirectorControlTrack | 9558 | — → 已裁剪 | 1 | 0 | — | 由 Stage 选择及采样镜头 |
| Audio | CampusDirectorControlTrack | 9555 | — → 已裁剪 | 1 | 0 | — | 由 Stage 原演出音源驱动 |
| Light | CampusDirectorControlTrack | 9561 | — | 1 | 0 | — | 原生主轴 |
| EquipmentController | CampusDirectorControlTrack | 9567 | — | 1 | 0 | — | 原生主轴 |
| Effect | CampusDirectorControlTrack | 9564 | — → 已裁剪 | 1 | 0 | — | 由 Stage 直接求值 Effect |
| Gobo | CampusDirectorControlTrack | 9560 | — | 1 | 0 | — | 原生主轴 |
| Monitor | CampusDirectorControlTrack | 9566 | — → 已裁剪 | 1 | 0 | — | 由 Stage 直接求值 Monitor |
| Environment | CampusDirectorControlTrack | 9559 | — → 已裁剪 | 1 | 0 | — | 由 Stage 直接求值 Environment |
| Mob | CampusDirectorControlTrack | 9563 | — → 已裁剪 | 1 | 0 | — | 原生目标只有标记 |
| Subtitle | CampusDirectorControlTrack | 9562 | — → 已裁剪 | 1 | 0 | — | 由 Stage 读取原始字幕时间 |
| Other | CampusDirectorControlTrack | 9553 | — → 已裁剪 | 1 | 0 | — | 由 Stage 直接求值 PropPresentation |
| Titan | CampusDirectorControlTrack | 9556 | — → 已裁剪 | 1 | 0 | — | 由 Stage 直接求值 Titan |
| Markers | MarkerTrack | 7254 | — | 0 | 74 | — | 原生主轴 |

### Actor

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| ActorLayout | MotionDefinePlayerTimelineTrack | 7239 | ActorLayout | 1 | 0 | — | 原轨保留 |
| Actor_00 | MotionDefinePlayerTimelineTrack | 7238 | — | 35 | 34 | — | 保留，运行时绑定摄影角色 |
| Actor_01 | MotionDefinePlayerTimelineTrack | 7237 | — | 3 | 2 | — | 保留，运行时绑定摄影角色 |
| Markers | MarkerTrack | 7252 | — | 0 | 74 | — | 原轨保留 |

### Camera

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Cinemachine | CinemachineTrack | 7501 | — | 74 | 0 | — | 保留原切镜，Stage 采样摄影相机 |
| Animations | GroupTrack | 8030 | — | 0 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_000 | AnimationTrack | 7525 | mot_live_jsna-006_in_c_000 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_001 | AnimationTrack | 7504 | mot_live_jsna-006_in_c_001 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_002 | AnimationTrack | 7556 | mot_live_jsna-006_in_c_002 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_003 | AnimationTrack | 7547 | mot_live_jsna-006_in_c_003 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_004 | AnimationTrack | 7494 | mot_live_jsna-006_in_c_004 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_005 | AnimationTrack | 7558 | mot_live_jsna-006_in_c_005 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_006 | AnimationTrack | 7509 | mot_live_jsna-006_in_c_006 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_007 | AnimationTrack | 7518 | mot_live_jsna-006_in_c_007 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_008 | AnimationTrack | 7520 | mot_live_jsna-006_in_c_008 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_009 | AnimationTrack | 7546 | mot_live_jsna-006_in_c_009 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_010 | AnimationTrack | 7486 | mot_live_jsna-006_in_c_010 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_011 | AnimationTrack | 7510 | mot_live_jsna-006_in_c_011 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_012 | AnimationTrack | 7521 | mot_live_jsna-006_in_c_012 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_013 | AnimationTrack | 7551 | mot_live_jsna-006_in_c_013 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_014 | AnimationTrack | 7528 | mot_live_jsna-006_in_c_014 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_015 | AnimationTrack | 7541 | mot_live_jsna-006_in_c_015 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_016 | AnimationTrack | 7532 | mot_live_jsna-006_in_c_016 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_017 | AnimationTrack | 7538 | mot_live_jsna-006_in_c_017 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_018 | AnimationTrack | 7540 | mot_live_jsna-006_in_c_018 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_019 | AnimationTrack | 7544 | mot_live_jsna-006_in_c_019 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_020 | AnimationTrack | 7492 | mot_live_jsna-006_in_c_020 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_021 | AnimationTrack | 7513 | mot_live_jsna-006_in_c_021 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_022 | AnimationTrack | 7502 | mot_live_jsna-006_in_c_022 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_023 | AnimationTrack | 7555 | mot_live_jsna-006_in_c_023 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_024 | AnimationTrack | 7554 | mot_live_jsna-006_in_c_024 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_025 | AnimationTrack | 7539 | mot_live_jsna-006_in_c_025 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_026 | AnimationTrack | 7545 | mot_live_jsna-006_in_c_026 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_027 | AnimationTrack | 7493 | mot_live_jsna-006_in_c_027 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_028 | AnimationTrack | 7553 | mot_live_jsna-006_in_c_028 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_029 | AnimationTrack | 7495 | mot_live_jsna-006_in_c_029 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_030 | AnimationTrack | 7531 | mot_live_jsna-006_in_c_030 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_031 | AnimationTrack | 7508 | mot_live_jsna-006_in_c_031 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_032 | AnimationTrack | 7512 | mot_live_jsna-006_in_c_032 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_033 | AnimationTrack | 7517 | mot_live_jsna-006_in_c_033 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_034 | AnimationTrack | 7543 | mot_live_jsna-006_in_c_034 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_035 | AnimationTrack | 7542 | mot_live_jsna-006_in_c_035 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_036 | AnimationTrack | 7515 | mot_live_jsna-006_in_c_036 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_037 | AnimationTrack | 7548 | mot_live_jsna-006_in_c_037 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_038 | AnimationTrack | 7519 | mot_live_jsna-006_in_c_038 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_039 | AnimationTrack | 7514 | mot_live_jsna-006_in_c_039 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_040 | AnimationTrack | 7499 | mot_live_jsna-006_in_c_040 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_041 | AnimationTrack | 7489 | mot_live_jsna-006_in_c_041 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_042 | AnimationTrack | 7530 | mot_live_jsna-006_in_c_042 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_043 | AnimationTrack | 7488 | mot_live_jsna-006_in_c_043 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_044 | AnimationTrack | 7537 | mot_live_jsna-006_in_c_044 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_045 | AnimationTrack | 7550 | mot_live_jsna-006_in_c_045 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_046 | AnimationTrack | 7526 | mot_live_jsna-006_in_c_046 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_047 | AnimationTrack | 7527 | mot_live_jsna-006_in_c_047 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_048 | AnimationTrack | 7552 | mot_live_jsna-006_in_c_048 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_049 | AnimationTrack | 7524 | mot_live_jsna-006_in_c_049 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_050 | AnimationTrack | 7491 | mot_live_jsna-006_in_c_050 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_051 | AnimationTrack | 7536 | mot_live_jsna-006_in_c_051 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_052 | AnimationTrack | 7534 | mot_live_jsna-006_in_c_052 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_053 | AnimationTrack | 7529 | mot_live_jsna-006_in_c_053 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_054 | AnimationTrack | 7490 | mot_live_jsna-006_in_c_054 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_055 | AnimationTrack | 7497 | mot_live_jsna-006_in_c_055 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_056 | AnimationTrack | 7483 | mot_live_jsna-006_in_c_056 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_057 | AnimationTrack | 7507 | mot_live_jsna-006_in_c_057 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_058 | AnimationTrack | 7484 | mot_live_jsna-006_in_c_058 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_059 | AnimationTrack | 7503 | mot_live_jsna-006_in_c_059 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_060 | AnimationTrack | 7498 | mot_live_jsna-006_in_c_060 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_061 | AnimationTrack | 7487 | mot_live_jsna-006_in_c_061 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_062 | AnimationTrack | 7533 | mot_live_jsna-006_in_c_062 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_063 | AnimationTrack | 7511 | mot_live_jsna-006_in_c_063 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_064 | AnimationTrack | 7557 | mot_live_jsna-006_in_c_064 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_065 | AnimationTrack | 7485 | mot_live_jsna-006_in_c_065 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_066 | AnimationTrack | 7549 | mot_live_jsna-006_in_c_066 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_067 | AnimationTrack | 7522 | mot_live_jsna-006_in_c_067 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_068 | AnimationTrack | 7506 | mot_live_jsna-006_in_c_068 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_069 | AnimationTrack | 7535 | mot_live_jsna-006_in_c_069 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_070 | AnimationTrack | 7500 | mot_live_jsna-006_in_c_070 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_071 | AnimationTrack | 7496 | mot_live_jsna-006_in_c_071 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_072 | AnimationTrack | 7505 | mot_live_jsna-006_in_c_072 | 1 | 0 | — | 原轨保留 |
| Animations / mot_live_jsna-006_in_c_073 | AnimationTrack | 7523 | mot_live_jsna-006_in_c_073 | 1 | 0 | — | 原轨保留 |
| Markers | MarkerTrack | 7245 | — | 0 | 74 | — | 原轨保留 |

### Audio

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| BGM | AudioTrack | 7034 | AudioSource | 1 | 0 | — | 由 Stage 播放原音源 |
| Voice | AudioTrack | 7033 | AudioSource_cheer | 0 | 0 | — | 源空轨 |
| Markers | MarkerTrack | 7240 | — | 0 | 74 | — | 保留在停用 Director |

### Light

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| BPM Marker | CampusBpmMarkerTrack | 9395 | — | 0 | 284 | — | 原生主轴驱动 |
| Light | GroupTrack | 8613 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / Animation Track | AnimationTrack | 7588 | Directional Light | 1 | 0 | — | 原生主轴驱动 |
| Light / Campus Light Track | CampusLightTrack | 7632 | Spot Light_C | 56 | 0 | — | 原生主轴驱动 |
| Light / Campus Light Track (1) | CampusLightTrack | 7636 | Spot Light_R | 56 | 0 | — | 原生主轴驱动 |
| Light / Campus Light Track (2) | CampusLightTrack | 7573 | Spot Light_L | 56 | 0 | — | 原生主轴驱动 |
| Light / Spot Light_S | GroupTrack | 8869 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / Spot Light_S / Campus Light Track | CampusLightTrack | 7605 | Spot Light_S | 19 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Actor | GroupTrack | 8204 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Actor / Campus Light Track | CampusLightTrack | 7575 | Point Light_Actor | 80 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Actor / Campus Light Track (1) | CampusLightTrack | 7586 | Point Light_Actor_02 | 13 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Actor / Campus Light Track (2) | CampusLightTrack | 7626 | Spot Light_Actor | 16 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage | GroupTrack | 8426 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Campus Light Track (4) | CampusLightTrack | 7593 | Spot Light_Stage | 25 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Campus Light Track | CampusLightTrack | 7609 | Spot Light_Stage_02 | 24 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Campus Light Track (1) | CampusLightTrack | 7581 | Spot Light_Stage_03 | 9 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Campus Light Track (1) | CampusLightTrack | 7620 | Spot Light_Stage_04 | 10 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Campus Light Track (2) | CampusLightTrack | 7628 | Spot Light_Stage_05 | 3 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Campus Light Track (3) | CampusLightTrack | 7637 | Spot Light_Stage_06 | 2 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Campus Light Track (4) | CampusLightTrack | 7624 | Point Light_Stage | 18 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Campus Light Track (4) | CampusLightTrack | 7592 | Point Light_Stage_02 | 15 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Campus Light Track (4) | CampusLightTrack | 7572 | Point Light_Stage_03 | 2 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice | GroupTrack | 10643 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice0 | GroupTrack | 8944 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice0 / Campus Light Track | CampusLightTrack | 7635 | Point Light_dice0 | 5 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice0 / Campus Light Track | CampusLightTrack | 7607 | Point Light_dice0_02 | 2 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice0 / Campus Light Track (1) | CampusLightTrack | 7610 | Spot Light_dice0 | 4 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice1 | GroupTrack | 9328 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice1 / Campus Light Track | CampusLightTrack | 7623 | Point Light_dice1 | 5 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice1 / Campus Light Track | CampusLightTrack | 7589 | Point Light_dice1_02 | 3 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice1 / Campus Light Track (1) | CampusLightTrack | 7594 | Spot Light_dice1 | 6 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice2 | GroupTrack | 8732 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice2 / Campus Light Track | CampusLightTrack | 7600 | Point Light_dice2 | 5 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice2 / Campus Light Track | CampusLightTrack | 7577 | Point Light_dice2_02 | 3 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice2 / Campus Light Track (1) | CampusLightTrack | 7611 | Spot Light_dice2 | 6 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice4 | GroupTrack | 9065 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice4 / Campus Light Track | CampusLightTrack | 7603 | Point Light_dice4 | 6 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice4 / Campus Light Track | CampusLightTrack | 7622 | Point Light_dice4_02 | 3 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice4 / Campus Light Track (2) | CampusLightTrack | 7579 | Spot Light_dice4 | 5 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice5 | GroupTrack | 8599 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice5 / Campus Light Track | CampusLightTrack | 7590 | Point Light_dice5 | 7 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice5 / Campus Light Track | CampusLightTrack | 7602 | Point Light_dice5_02 | 3 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice5 / Campus Light Track (1) | CampusLightTrack | 7639 | Spot Light_dice5 | 4 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice6 | GroupTrack | 8905 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice6 / Campus Light Track | CampusLightTrack | 7640 | Point Light_dice6 | 5 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice6 / Campus Light Track | CampusLightTrack | 7585 | Point Light_dice6_02 | 3 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Stage / Dice / dice6 / Campus Light Track (1) | CampusLightTrack | 7596 | Spot Light_dice6 | 6 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment | GroupTrack | 10680 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / C | GroupTrack | 8446 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / C / Campus Light Track | CampusLightTrack | 7627 | Spot Light_C1 | 16 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / C / Campus Light Track | CampusLightTrack | 7629 | Spot Light_C4 | 16 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / C / Campus Light Track | CampusLightTrack | 7576 | Spot Light_C7 | 19 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / C / Campus Light Track | CampusLightTrack | 7613 | Spot Light_C9 | 14 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / C / Campus Light Track | CampusLightTrack | 7597 | Spot Light_C10 | 16 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / C / Campus Light Track | CampusLightTrack | 7606 | Spot Light_C12 | 19 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / F | GroupTrack | 8167 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / F / Campus Light Track | CampusLightTrack | 7614 | Spot Light_F5 | 1 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / F / Campus Light Track | CampusLightTrack | 7631 | Spot Light_F6 | 1 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / F / Campus Light Track | CampusLightTrack | 7619 | Spot Light_F7 | 1 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / F / Campus Light Track | CampusLightTrack | 7615 | Spot Light_F8 | 1 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / F / Campus Light Track | CampusLightTrack | 7574 | Spot Light_F9 | 1 | 0 | — | 原生主轴驱动 |
| Light / RealLight_Equipment / F / Campus Light Track | CampusLightTrack | 7595 | Spot Light_F10 | 1 | 0 | — | 原生主轴驱动 |
| Light / LightShaft | GroupTrack | 8197 | — | 0 | 0 | — | 原生主轴驱动 |
| Light / LightShaft / Campus Light Track (4) | CampusLightTrack | 7584 | LightShaft | 44 | 0 | — | 原生主轴驱动 |
| Noise2 | CampusVolumeProfileTimelineTrack | 7633 | Noise2 | 11 | 0 | — | 原生主轴驱动 |
| Noise | CampusVolumeProfileTimelineTrack | 7601 | Noise | 32 | 0 | — | 原生主轴驱动 |
| Override2 | CampusVolumeProfileTimelineTrack | 7578 | Override2 | 13 | 0 | — | 原生主轴驱动 |
| Override | CampusVolumeProfileTimelineTrack | 7630 | Override | 198 | 0 | — | 原生主轴驱动 |
| Dof | CampusVolumeProfileTimelineTrack | 7618 | Dof | 26 | 0 | — | 原生主轴驱动 |
| Rim | CampusVolumeProfileTimelineTrack | 7582 | Rim | 35 | 0 | — | 原生主轴驱动 |
| Paraffin | CampusVolumeProfileTimelineTrack | 7583 | Paraffin | 38 | 0 | — | 原生主轴驱动 |
| Cut | CampusVolumeProfileTimelineTrack | 7571 | Cut | 149 | 0 | — | 原生主轴驱动 |
| Fog2 | CampusVolumeProfileTimelineTrack | 7598 | Fog2 | 36 | 0 | — | 原生主轴驱动 |
| Fog | CampusVolumeProfileTimelineTrack | 7634 | Fog | 38 | 0 | — | 原生主轴驱动 |
| LightMap2 | CampusVolumeProfileTimelineTrack | 7612 | LightMap2 | 8 | 0 | — | 原生主轴驱动 |
| LightMap | CampusVolumeProfileTimelineTrack | 7621 | LightMap | 26 | 0 | — | 原生主轴驱动 |
| LensFlare | GroupTrack | 8896 | — | 0 | 0 | — | 原生主轴驱动 |
| LensFlare / lensflare | ControlTrack | 7587 | — | 8 | 0 | — | 原生主轴驱动 |
| LensFlare / Animation Track (3) | AnimationTrack | 7616 | LensFlare_cut-002 | 0 | 0 | 187 | 原生主轴驱动 |
| LensFlare / Animation Track | AnimationTrack | 7638 | LensFlare_cut-015_01 | 0 | 0 | 184 | 原生主轴驱动 |
| LensFlare / Animation Track (1) | AnimationTrack | 7599 | LensFlare_cut-015_02 | 0 | 0 | 183 | 原生主轴驱动 |
| LensFlare / Animation Track (2) | AnimationTrack | 7617 | LensFlare_cut-016 | 0 | 0 | 188 | 原生主轴驱动 |
| Track Group | GroupTrack | 8298 | — | 0 | 0 | — | 原生主轴驱动 |
| Track Group / Animation Track (1) | AnimationTrack | 7625 | cut-025 | 0 | 0 | 185 | 原生主轴驱动 |
| Track Group / Animation Track | AnimationTrack | 7608 | cut-039 | 0 | 0 | 186 | 原生主轴驱动 |
| Track Group / Animation Track (2) | AnimationTrack | 7580 | cut-070 | 0 | 0 | 182 | 原生主轴驱动 |
| Track Group / Animation Track (3) | AnimationTrack | 7591 | cut-071 | 0 | 0 | 189 | 原生主轴驱动 |
| Markers | MarkerTrack | 7247 | — | 0 | 74 | — | 原生主轴驱动 |

### EquipmentController

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| A | GroupTrack | 9475 | — | 0 | 0 | — | 原生主轴驱动 |
| A / Live Equipment Light Track (4) | LiveEquipmentLightTrack | 3122 | A02 | 0 | 0 | — | 原生主轴驱动 |
| A / Live Equipment Light Track (4) / int | LiveEquipmentLightTrack | 3166 | — | 2 | 0 | — | 原生主轴驱动 |
| A / Live Equipment Light Track (3) | LiveEquipmentLightTrack | 3070 | A03-04-08 | 0 | 0 | — | 原生主轴驱动 |
| A / Live Equipment Light Track | LiveEquipmentLightTrack | 3069 | A_g | 0 | 0 | — | 原生主轴驱动 |
| A / Live Equipment Light Track / int | LiveEquipmentLightTrack | 3193 | — | 2 | 0 | — | 原生主轴驱动 |
| A / Live Equipment Light Track / rot | LiveEquipmentLightTrack | 3209 | — | 1 | 0 | — | 原生主轴驱动 |
| A / Live Equipment Light Track | LiveEquipmentLightTrack | 3119 | A_k | 0 | 0 | — | 原生主轴驱动 |
| A / Live Equipment Light Track / int | LiveEquipmentLightTrack | 3163 | — | 2 | 0 | — | 原生主轴驱动 |
| A / Live Equipment Light Track / rot | LiveEquipmentLightTrack | 3203 | — | 1 | 0 | — | 原生主轴驱动 |
| A / LiveEquipmentLightTrack | LiveEquipmentLightTrack | 3130 | A_all | 1 | 0 | — | 原生主轴驱动 |
| B | GroupTrack | 9484 | — | 0 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track | LiveEquipmentLightTrack | 3139 | B02 | 0 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track / int | LiveEquipmentLightTrack | 3164 | — | 2 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (2) | LiveEquipmentLightTrack | 3148 | B04 | 1 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (2) | LiveEquipmentLightTrack | 3102 | B08 | 1 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (2) | LiveEquipmentLightTrack | 3136 | B01-07 | 1 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (2) / int | LiveEquipmentLightTrack | 3216 | — | 2 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (2) / rot | LiveEquipmentLightTrack | 3224 | — | 1 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (2) | LiveEquipmentLightTrack | 3141 | B02-05-06 | 1 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (2) / int | LiveEquipmentLightTrack | 3239 | — | 2 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (2) / rot | LiveEquipmentLightTrack | 3157 | — | 6 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (3) | LiveEquipmentLightTrack | 3151 | B_g | 0 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (3) / int | LiveEquipmentLightTrack | 3190 | — | 2 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (3) / rot | LiveEquipmentLightTrack | 3214 | — | 1 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (4) | LiveEquipmentLightTrack | 3120 | B_k | 0 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (4) / int | LiveEquipmentLightTrack | 3232 | — | 2 | 0 | — | 原生主轴驱动 |
| B / Live Equipment Light Track (4) / rot | LiveEquipmentLightTrack | 3226 | — | 1 | 0 | — | 原生主轴驱动 |
| B / LiveEquipmentLightTrack (1) | LiveEquipmentLightTrack | 3068 | B_all | 1 | 0 | — | 原生主轴驱动 |
| C | GroupTrack | 9481 | — | 0 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3082 | C02 | 6 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3178 | — | 10 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3112 | C03 | 4 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3210 | — | 10 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track | LiveEquipmentLightTrack | 3115 | C06 | 3 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track / int | LiveEquipmentLightTrack | 3161 | — | 2 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3087 | C09 | 1 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (2) | LiveEquipmentLightTrack | 3074 | C10 | 2 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (2) / int | LiveEquipmentLightTrack | 3199 | — | 10 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) | LiveEquipmentLightTrack | 3095 | C12 | 3 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) / int | LiveEquipmentLightTrack | 3191 | — | 10 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (4) | LiveEquipmentLightTrack | 3110 | C13 | 1 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) | LiveEquipmentLightTrack | 3078 | C01-02 | 19 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) / int | LiveEquipmentLightTrack | 3229 | — | 9 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) / rot | LiveEquipmentLightTrack | 3220 | — | 16 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) | LiveEquipmentLightTrack | 3108 | C03-04 | 19 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) / int | LiveEquipmentLightTrack | 3192 | — | 9 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) / rot | LiveEquipmentLightTrack | 3176 | — | 15 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) | LiveEquipmentLightTrack | 3084 | C07-09 | 19 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) / int | LiveEquipmentLightTrack | 3254 | — | 9 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) / rot | LiveEquipmentLightTrack | 3156 | — | 15 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) | LiveEquipmentLightTrack | 3085 | C10-12 | 19 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) / int | LiveEquipmentLightTrack | 3200 | — | 9 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) / rot | LiveEquipmentLightTrack | 3252 | — | 15 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) | LiveEquipmentLightTrack | 3107 | C01-07-09 | 1 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) / int | LiveEquipmentLightTrack | 3180 | — | 2 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) / rot | LiveEquipmentLightTrack | 3205 | — | 5 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) | LiveEquipmentLightTrack | 3079 | C04-10-12 | 1 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) / int | LiveEquipmentLightTrack | 3248 | — | 2 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) / rot | LiveEquipmentLightTrack | 3245 | — | 6 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) | LiveEquipmentLightTrack | 3101 | C00-02-06-08 | 1 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) / int | LiveEquipmentLightTrack | 3242 | — | 2 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) / rot | LiveEquipmentLightTrack | 3158 | — | 5 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) | LiveEquipmentLightTrack | 3146 | C03-05-11-13 | 1 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) / int | LiveEquipmentLightTrack | 3215 | — | 2 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (5) / rot | LiveEquipmentLightTrack | 3187 | — | 5 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (3) | LiveEquipmentLightTrack | 3099 | C08-09-10-11 | 2 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (7) | LiveEquipmentLightTrack | 3121 | C_g | 0 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (7) / int | LiveEquipmentLightTrack | 3167 | — | 2 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (7) / rot | LiveEquipmentLightTrack | 3222 | — | 2 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (7) | LiveEquipmentLightTrack | 3131 | C_k | 0 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (7) / int | LiveEquipmentLightTrack | 3206 | — | 2 | 0 | — | 原生主轴驱动 |
| C / Live Equipment Light Track (7) / rot | LiveEquipmentLightTrack | 3244 | — | 1 | 0 | — | 原生主轴驱动 |
| C / LiveEquipmentLightTrack (2) | LiveEquipmentLightTrack | 3145 | C_all | 4 | 0 | — | 原生主轴驱动 |
| C / LiveEquipmentLightTrack (2) / rot | LiveEquipmentLightTrack | 3260 | — | 10 | 0 | — | 原生主轴驱动 |
| E | GroupTrack | 9480 | — | 0 | 0 | — | 原生主轴驱动 |
| E / Live Equipment Light Track | LiveEquipmentLightTrack | 3134 | E00 | 17 | 0 | — | 原生主轴驱动 |
| E / Live Equipment Light Track / int | LiveEquipmentLightTrack | 3184 | — | 11 | 0 | — | 原生主轴驱动 |
| F | GroupTrack | 9479 | — | 0 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3111 | F01 | 3 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3246 | — | 50 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3129 | F02 | 8 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3171 | — | 50 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3072 | F03 | 3 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3251 | — | 50 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3127 | F04 | 1 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3159 | — | 25 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (2) | LiveEquipmentLightTrack | 3098 | F05 | 1 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3147 | F06 | 6 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3177 | — | 2 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (2) | LiveEquipmentLightTrack | 3106 | F09 | 6 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (2) / int | LiveEquipmentLightTrack | 3223 | — | 2 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (2) | LiveEquipmentLightTrack | 3091 | F10 | 1 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track | LiveEquipmentLightTrack | 3081 | F00-04 | 10 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track / int | LiveEquipmentLightTrack | 3204 | — | 55 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3140 | F01-03 | 8 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3221 | — | 3 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3089 | F05-10 | 8 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3144 | F06-09 | 8 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3124 | F07-08 | 8 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3094 | F01-02-03 | 19 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3196 | — | 2 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3071 | F05-06-07 | 36 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3262 | — | 69 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) / rot | LiveEquipmentLightTrack | 3235 | — | 17 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3073 | F08-09-10 | 36 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3258 | — | 69 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) / rot | LiveEquipmentLightTrack | 3230 | — | 18 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3143 | F05-06-09-10 | 1 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3097 | F00-01-02-03-04-05-07-08-10 | 33 | 0 | — | 原生主轴驱动 |
| F / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3165 | — | 14 | 0 | — | 原生主轴驱动 |
| F / LiveEquipmentLightTrack (13) | LiveEquipmentLightTrack | 3077 | F_all | 25 | 0 | — | 原生主轴驱动 |
| F / LiveEquipmentLightTrack (13) / int | LiveEquipmentLightTrack | 3217 | — | 25 | 0 | — | 原生主轴驱动 |
| F / LiveEquipmentLightTrack (13) / col | LiveEquipmentLightTrack | 3160 | — | 16 | 0 | — | 原生主轴驱动 |
| N | GroupTrack | 9476 | — | 0 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (4) | LiveEquipmentLaserTrack | 3092 | N00 | 4 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (4) / int | LiveEquipmentLaserTrack | 3202 | — | 3 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (4) | LiveEquipmentLaserTrack | 3100 | N01 | 4 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (4) / int | LiveEquipmentLaserTrack | 3212 | — | 3 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (4) | LiveEquipmentLaserTrack | 3096 | N03 | 3 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (4) / int | LiveEquipmentLaserTrack | 3198 | — | 3 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (4) | LiveEquipmentLaserTrack | 3126 | N04 | 6 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (4) / int | LiveEquipmentLaserTrack | 3175 | — | 3 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) | LiveEquipmentLaserTrack | 3090 | N05 | 1 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) / col | LiveEquipmentLaserTrack | 3236 | — | 1 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) | LiveEquipmentLaserTrack | 3113 | N06 | 4 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) / int | LiveEquipmentLaserTrack | 3227 | — | 3 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) / col | LiveEquipmentLaserTrack | 3181 | — | 1 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (2) | LiveEquipmentLaserTrack | 3118 | N07 | 7 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (2) / int | LiveEquipmentLaserTrack | 3195 | — | 46 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (2) / col | LiveEquipmentLaserTrack | 3208 | — | 1 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) | LiveEquipmentLaserTrack | 3075 | N08 | 7 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) / int | LiveEquipmentLaserTrack | 3170 | — | 5 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) / col | LiveEquipmentLaserTrack | 3247 | — | 1 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (2) | LiveEquipmentLaserTrack | 3114 | N09 | 6 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (2) / int | LiveEquipmentLaserTrack | 3249 | — | 46 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (2) / col | LiveEquipmentLaserTrack | 3207 | — | 1 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) | LiveEquipmentLaserTrack | 3132 | N10 | 9 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) / int | LiveEquipmentLaserTrack | 3240 | — | 5 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) | LiveEquipmentLaserTrack | 3135 | N11 | 8 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) / int | LiveEquipmentLaserTrack | 3201 | — | 5 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) | LiveEquipmentLaserTrack | 3149 | N12 | 5 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) / int | LiveEquipmentLaserTrack | 3255 | — | 5 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) | LiveEquipmentLaserTrack | 3138 | N13 | 5 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (3) / int | LiveEquipmentLaserTrack | 3213 | — | 5 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (1) | LiveEquipmentLaserTrack | 3153 | N12-13 | 5 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (1) / int | LiveEquipmentLaserTrack | 3241 | — | 2 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track (1) / col | LiveEquipmentLaserTrack | 3250 | — | 2 | 0 | — | 原生主轴驱动 |
| N / Live Equipment Laser Track | LiveEquipmentLaserTrack | 3116 | N_all | 1 | 0 | — | 原生主轴驱动 |
| O | GroupTrack | 9482 | — | 0 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (2) | LiveEquipmentLightTrack | 3154 | O00-03 | 51 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (2) / int | LiveEquipmentLightTrack | 3194 | — | 8 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (2) / rot | LiveEquipmentLightTrack | 3168 | — | 9 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (3) | LiveEquipmentLightTrack | 3123 | O01-04 | 66 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (3) / int | LiveEquipmentLightTrack | 3237 | — | 8 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (3) / rot | LiveEquipmentLightTrack | 3174 | — | 8 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (2) | LiveEquipmentLightTrack | 3067 | O02-05 | 50 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (2) / int | LiveEquipmentLightTrack | 3256 | — | 8 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (2) / rot | LiveEquipmentLightTrack | 3234 | — | 7 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3088 | O_l | 6 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3173 | — | 6 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (4) | LiveEquipmentLightTrack | 3076 | O_r | 2 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track (4) / int | LiveEquipmentLightTrack | 3259 | — | 2 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track | LiveEquipmentLightTrack | 3103 | O_all | 19 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track / int | LiveEquipmentLightTrack | 3231 | — | 9 | 0 | — | 原生主轴驱动 |
| O / Live Equipment Light Track / rot | LiveEquipmentLightTrack | 3228 | — | 2 | 0 | — | 原生主轴驱动 |
| Q | GroupTrack | 9485 | — | 0 | 0 | — | 原生主轴驱动 |
| Q / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3128 | Q03 | 8 | 0 | — | 原生主轴驱动 |
| Q / Live Equipment Light Track | LiveEquipmentLightTrack | 3109 | Q00-02 | 2 | 0 | — | 原生主轴驱动 |
| Q / LiveEquipmentLightTrack (12) | LiveEquipmentLightTrack | 3125 | Q_all | 76 | 0 | — | 原生主轴驱动 |
| Q / LiveEquipmentLightTrack (12) / int | LiveEquipmentLightTrack | 3257 | — | 128 | 0 | — | 原生主轴驱动 |
| Q / LiveEquipmentLightTrack (12) / col | LiveEquipmentLightTrack | 3188 | — | 13 | 0 | — | 原生主轴驱动 |
| R | GroupTrack | 9478 | — | 0 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3117 | R03 | 69 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3182 | — | 112 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (1) / col | LiveEquipmentLightTrack | 3172 | — | 12 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (4) | LiveEquipmentLightTrack | 3150 | R01-02 | 1 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track | LiveEquipmentLightTrack | 3137 | R07-08 | 72 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track / int | LiveEquipmentLightTrack | 3211 | — | 142 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track / col | LiveEquipmentLightTrack | 3185 | — | 16 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (3) | LiveEquipmentLightTrack | 3086 | R06-09 | 70 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (3) / int | LiveEquipmentLightTrack | 3261 | — | 142 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (3) / col | LiveEquipmentLightTrack | 3186 | — | 14 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (3) | LiveEquipmentLightTrack | 3080 | R05-10 | 68 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (3) / int | LiveEquipmentLightTrack | 3225 | — | 137 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (3) / col | LiveEquipmentLightTrack | 3183 | — | 14 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (2) | LiveEquipmentLightTrack | 3104 | R12-13 | 64 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (2) / int | LiveEquipmentLightTrack | 3179 | — | 108 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (2) / col | LiveEquipmentLightTrack | 3238 | — | 10 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (2) | LiveEquipmentLightTrack | 3093 | R11-14 | 68 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (2) / int | LiveEquipmentLightTrack | 3253 | — | 111 | 0 | — | 原生主轴驱动 |
| R / Live Equipment Light Track (2) / col | LiveEquipmentLightTrack | 3169 | — | 14 | 0 | — | 原生主轴驱动 |
| R / LiveEquipmentLightTrack (12) | LiveEquipmentLightTrack | 3152 | R_all | 77 | 0 | — | 原生主轴驱动 |
| R / LiveEquipmentLightTrack (12) / int | LiveEquipmentLightTrack | 3189 | — | 114 | 0 | — | 原生主轴驱动 |
| R / LiveEquipmentLightTrack (12) / col | LiveEquipmentLightTrack | 3219 | — | 17 | 0 | — | 原生主轴驱动 |
| S | GroupTrack | 9477 | — | 0 | 0 | — | 原生主轴驱动 |
| S / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3083 | S01 | 92 | 0 | — | 原生主轴驱动 |
| S / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3155 | — | 81 | 0 | — | 原生主轴驱动 |
| S / Live Equipment Light Track (1) / col | LiveEquipmentLightTrack | 3243 | — | 5 | 0 | — | 原生主轴驱动 |
| S / Live Equipment Light Track (1) | LiveEquipmentLightTrack | 3105 | S00-02 | 92 | 0 | — | 原生主轴驱动 |
| S / Live Equipment Light Track (1) / int | LiveEquipmentLightTrack | 3197 | — | 81 | 0 | — | 原生主轴驱动 |
| S / Live Equipment Light Track (1) / col | LiveEquipmentLightTrack | 3162 | — | 5 | 0 | — | 原生主轴驱动 |
| S / LiveEquipmentLightTrack (12) | LiveEquipmentLightTrack | 3133 | S_all | 16 | 0 | — | 原生主轴驱动 |
| S / LiveEquipmentLightTrack (12) / int | LiveEquipmentLightTrack | 3218 | — | 71 | 0 | — | 原生主轴驱动 |
| S / LiveEquipmentLightTrack (12) / col | LiveEquipmentLightTrack | 3233 | — | 12 | 0 | — | 原生主轴驱动 |
| Y | GroupTrack | 9483 | — | 0 | 0 | — | 原生主轴驱动 |
| Y / Live Equipment Directional Light Track | LiveEquipmentDirectionalLightTrack | 3142 | Y00 | 118 | 0 | — | 原生主轴驱动 |
| Markers | MarkerTrack | 7251 | — | 0 | 74 | — | 原生主轴驱动 |

### Effect

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| stage_dust | GroupTrack | 8127 | — | 0 | 0 | — | 原轨保留 |
| stage_dust / dust | ControlTrack | 7565 | — | 1 | 0 | — | 原轨保留 |
| stage_dust / dust_point | ControlTrack | 10261 | — | 1 | 0 | — | 原轨保留 |
| smoke_floor | GroupTrack | 8129 | — | 0 | 0 | — | 原轨保留 |
| smoke_floor / smoke_floor | ControlTrack | 10234 | — | 1 | 0 | — | 原轨保留 |
| smoke_floor / smoke_floor_02 | ControlTrack | 10258 | — | 1 | 0 | — | 原轨保留 |
| smoke_floor / smoke_floor_03 | ControlTrack | 10299 | — | 1 | 0 | — | 原轨保留 |
| smoke_floor / smoke_floor_04 | ControlTrack | 10227 | — | 1 | 0 | — | 原轨保留 |
| fog | GroupTrack | 8134 | — | 0 | 0 | — | 原轨保留 |
| fog / Cut-000 | GroupTrack | 10306 | — | 0 | 0 | — | 原轨保留 |
| fog / Cut-000 / fog_near | ControlTrack | 13159 | — | 1 | 0 | — | 原轨保留 |
| fog / Cut-000 / fog_mid | ControlTrack | 13163 | — | 1 | 0 | — | 原轨保留 |
| fog / Cut-000 / fog_far | ControlTrack | 13158 | — | 1 | 0 | — | 原轨保留 |
| fog / Cut-000 / fog_detail | ControlTrack | 13160 | — | 1 | 0 | — | 原轨保留 |
| fog / Cut-001-003 | GroupTrack | 10295 | — | 0 | 0 | — | 原轨保留 |
| fog / Cut-001-003 / fog_R | ControlTrack | 13162 | — | 1 | 0 | — | 原轨保留 |
| fog / Cut-001-003 / fog_L | ControlTrack | 13156 | — | 1 | 0 | — | 原轨保留 |
| fog / Cut-001-003 / fog_detail | ControlTrack | 13157 | — | 2 | 0 | — | 原轨保留 |
| fog / Cut-001-003 / fog_detail_02 | ControlTrack | 13161 | — | 2 | 0 | — | 原轨保留 |
| fog / Cut-001-003 / fog_detail_03 | ControlTrack | 13164 | — | 2 | 0 | — | 原轨保留 |
| fog / Cut-001-003 / fog_detail_04 | ControlTrack | 13155 | — | 1 | 0 | — | 原轨保留 |
| flare_shine | GroupTrack | 8128 | — | 0 | 0 | — | 原轨保留 |
| flare_shine / flare_shine | ControlTrack | 10254 | — | 3 | 0 | — | 原轨保留 |
| flare_shine / Animation Track | AnimationTrack | 7567 | eff_ps_live_flare_shine_002_lp_cut-017 | 0 | 0 | 181 | 原轨保留 |
| flare_shine / Interlude | GroupTrack | 8131 | — | 0 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_F1 | ControlTrack | 10308 | — | 5 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_F2 | ControlTrack | 10286 | — | 5 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_F3 | ControlTrack | 10244 | — | 5 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_F4 | ControlTrack | 10285 | — | 1 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_F5 | ControlTrack | 10307 | — | 4 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_F7 | ControlTrack | 10305 | — | 4 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_F8 | ControlTrack | 10223 | — | 4 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_F10 | ControlTrack | 10252 | — | 4 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_C2 | ControlTrack | 10246 | — | 5 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_C3 | ControlTrack | 10241 | — | 3 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_C7 | ControlTrack | 10236 | — | 2 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_C8 | ControlTrack | 10267 | — | 2 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_C9 | ControlTrack | 10253 | — | 5 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_C10 | ControlTrack | 10280 | — | 5 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_C11 | ControlTrack | 10239 | — | 1 | 0 | — | 原轨保留 |
| flare_shine / Interlude / flare_shine_C12 | ControlTrack | 10268 | — | 4 | 0 | — | 原轨保留 |
| flare_shine / Interlude / Animation Track (1) | AnimationTrack | 7563 | Interlude | 0 | 0 | 178 | 原轨保留 |
| flame_mushroom | GroupTrack | 8133 | — | 0 | 0 | — | 原轨保留 |
| flame_mushroom / flame_mushroom | ControlTrack | 10321 | — | 1 | 0 | — | 原轨保留 |
| flame_mushroom / Animation Track | AnimationTrack | 7562 | eff_ps_live_flame_mushroom_jet_001_in | 0 | 0 | 176 | 原轨保留 |
| flame_mushroom / flame_mushroom_02 | ControlTrack | 10289 | — | 1 | 0 | — | 原轨保留 |
| flame_mushroom / Animation Track (1) | AnimationTrack | 7561 | eff_ps_live_flame_mushroom_jet_001_in_02 | 0 | 0 | 177 | 原轨保留 |
| flame_mushroom / flame_mushroom_03 | ControlTrack | 10316 | — | 1 | 0 | — | 原轨保留 |
| flame_mushroom / Animation Track (2) | AnimationTrack | 7560 | eff_ps_live_flame_mushroom_jet_001_in_03 | 0 | 0 | 179 | 原轨保留 |
| flame_mushroom / flame_mushroom_04 | ControlTrack | 10269 | — | 1 | 0 | — | 原轨保留 |
| flame_mushroom / Animation Track (3) | AnimationTrack | 7566 | eff_ps_live_flame_mushroom_jet_001_in_04 | 0 | 0 | 180 | 原轨保留 |
| star_eye | GroupTrack | 8132 | — | 0 | 0 | — | 原轨保留 |
| star_eye / star_eye | ControlTrack | 10296 | — | 1 | 0 | — | 原轨保留 |
| shock_ring | GroupTrack | 8130 | — | 0 | 0 | — | 原轨保留 |
| shock_ring / shock_ring | ControlTrack | 10282 | — | 1 | 0 | — | 原轨保留 |
| shock_ring / shock_ring_02 | ControlTrack | 10257 | — | 1 | 0 | — | 原轨保留 |
| sweat | GroupTrack | 8135 | — | 0 | 0 | — | 原轨保留 |
| sweat / sweat | ControlTrack | 10300 | — | 7 | 0 | — | 原轨保留 |
| sweat / sweat_02 | ControlTrack | 10275 | — | 1 | 0 | — | 原轨保留 |
| Markers | MarkerTrack | 7246 | — | 0 | 74 | — | 原轨保留 |

### Gobo

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Gobo_cut-001 | GroupTrack | 7912 | — | 0 | 0 | — | 原生主轴驱动 |
| Gobo_cut-001 / Animation Track | AnimationTrack | 7440 | Spot Light_Gobo_cut-001 | 0 | 0 | 164 | 原生主轴驱动 |
| Gobo_cut-001 / Animation Track / int | AnimationTrack | 7865 | — | 5 | 0 | — | 原生主轴驱动 |
| Gobo_cut-001 / Animation Track | AnimationTrack | 7441 | Spot Light_Gobo_cut-001_02 | 0 | 0 | 169 | 原生主轴驱动 |
| Gobo_cut-001 / Animation Track / int | AnimationTrack | 7908 | — | 5 | 0 | — | 原生主轴驱动 |
| Gobo_cut-001 / Animation Track | AnimationTrack | 7449 | Spot Light_Gobo_cut-001_03 | 0 | 0 | 162 | 原生主轴驱动 |
| Gobo_cut-001 / Animation Track / int | AnimationTrack | 7808 | — | 5 | 0 | — | 原生主轴驱动 |
| Gobo_cut-001 / Animation Track | AnimationTrack | 7445 | Spot Light_Gobo_cut-001_04 | 0 | 0 | 170 | 原生主轴驱动 |
| Gobo_cut-001 / Animation Track / int | AnimationTrack | 7851 | — | 5 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi | GroupTrack | 7837 | — | 0 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / C | GroupTrack | 7748 | — | 0 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / C / Campus Light Track | CampusLightTrack | 7435 | Spot Light_Gobo_C0 | 15 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / C / Campus Light Track | CampusLightTrack | 7456 | Spot Light_Gobo_C1 | 14 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / C / Campus Light Track | CampusLightTrack | 7426 | Spot Light_Gobo_C2 | 15 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / C / Campus Light Track | CampusLightTrack | 7425 | Spot Light_Gobo_C3 | 14 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / C / Campus Light Track | CampusLightTrack | 7448 | Spot Light_Gobo_C4 | 15 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / C / Campus Light Track | CampusLightTrack | 7437 | Spot Light_Gobo_C5 | 14 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / C / Campus Light Track | CampusLightTrack | 7431 | Spot Light_Gobo_C7 | 14 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / C / Campus Light Track | CampusLightTrack | 7424 | Spot Light_Gobo_C8 | 10 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / C / Campus Light Track | CampusLightTrack | 7432 | Spot Light_Gobo_C9 | 14 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / C / Campus Light Track | CampusLightTrack | 7450 | Spot Light_Gobo_C10 | 15 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / C / Campus Light Track | CampusLightTrack | 7439 | Spot Light_Gobo_C11 | 5 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / F | GroupTrack | 7916 | — | 0 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / F / Campus Light Track | CampusLightTrack | 7423 | Spot Light_Gobo_F1 | 22 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / F / Campus Light Track | CampusLightTrack | 7430 | Spot Light_Gobo_F3 | 20 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / F / Campus Light Track | CampusLightTrack | 7455 | Spot Light_Gobo_F6 | 22 | 0 | — | 原生主轴驱动 |
| Gobo_1sabi / F / Campus Light Track | CampusLightTrack | 7446 | Spot Light_Gobo_F9 | 21 | 0 | — | 原生主轴驱动 |
| Gobo_cut-026 | GroupTrack | 7942 | — | 0 | 0 | — | 原生主轴驱动 |
| Gobo_cut-026 / Animation Track | AnimationTrack | 7443 | Spot Light_Gobo_cut-026 | 0 | 0 | — | 原生主轴驱动 |
| Gobo_cut-026 / Animation Track / int | AnimationTrack | 7930 | — | 3 | 0 | — | 原生主轴驱动 |
| Gobo_cut-026 / Animation Track (1) | AnimationTrack | 7452 | Spot Light_Gobo_cut-026_02 | 0 | 0 | — | 原生主轴驱动 |
| Gobo_cut-026 / Animation Track (1) / int | AnimationTrack | 7867 | — | 3 | 0 | — | 原生主轴驱动 |
| Gobo_cut-027 | GroupTrack | 7835 | — | 0 | 0 | — | 原生主轴驱动 |
| Gobo_cut-027 / Animation Track (1) | AnimationTrack | 7453 | Spot Light_Gobo_cut-027 | 0 | 0 | 173 | 原生主轴驱动 |
| Gobo_cut-027 / Animation Track (1) / int | AnimationTrack | 7779 | — | 3 | 0 | — | 原生主轴驱动 |
| Gobo_cut_039 | GroupTrack | 7777 | — | 0 | 0 | — | 原生主轴驱动 |
| Gobo_cut_039 / Animation Track | AnimationTrack | 7433 | Spot Light_Gobo_cut-039_F01 | 0 | 0 | 167 | 原生主轴驱动 |
| Gobo_cut_039 / Animation Track / int | AnimationTrack | 7829 | — | 7 | 0 | — | 原生主轴驱动 |
| Gobo_cut_039 / Animation Track | AnimationTrack | 7427 | Spot Light_Gobo_cut-039_F03 | 0 | 0 | 168 | 原生主轴驱动 |
| Gobo_cut_039 / Animation Track / int | AnimationTrack | 7755 | — | 7 | 0 | — | 原生主轴驱动 |
| Gobo_cut_039 / Animation Track | AnimationTrack | 7451 | Spot Light_Gobo_cut-039 | 0 | 0 | 175 | 原生主轴驱动 |
| Gobo_cut_039 / Animation Track / int | AnimationTrack | 7896 | — | 7 | 0 | — | 原生主轴驱动 |
| Gobo_cut_039 / Animation Track | AnimationTrack | 7447 | Spot Light_Gobo_cut-039_02 | 0 | 0 | 166 | 原生主轴驱动 |
| Gobo_cut_039 / Animation Track / int | AnimationTrack | 7793 | — | 7 | 0 | — | 原生主轴驱动 |
| Gobo_cut_039 / Animation Track | AnimationTrack | 7428 | Spot Light_Gobo_cut-039_03 | 0 | 0 | 160 | 原生主轴驱动 |
| Gobo_cut_039 / Animation Track / int | AnimationTrack | 7791 | — | 3 | 0 | — | 原生主轴驱动 |
| Gobo_InterludeCRI | GroupTrack | 7711 | — | 0 | 0 | — | 原生主轴驱动 |
| Gobo_InterludeCRI / Spot Light_Gobo_InterludeCRI_A | GroupTrack | 7905 | — | 0 | 0 | — | 原生主轴驱动 |
| Gobo_InterludeCRI / Spot Light_Gobo_InterludeCRI_A / Animation Track | AnimationTrack | 7422 | Spot Light_Gobo_InterludeCRI_A | 0 | 0 | 159 | 原生主轴驱动 |
| Gobo_InterludeCRI / Spot Light_Gobo_InterludeCRI_A / Animation Track / int | AnimationTrack | 7838 | — | 5 | 0 | — | 原生主轴驱动 |
| Gobo_InterludeCRI / Spot Light_Gobo_InterludeCRI_A / Animation Track (1) | AnimationTrack | 7444 | Spot Light_Gobo_InterludeCRI_A_02 | 0 | 0 | 161 | 原生主轴驱动 |
| Gobo_InterludeCRI / Spot Light_Gobo_InterludeCRI_A / Animation Track (1) / int | AnimationTrack | 7898 | — | 6 | 0 | — | 原生主轴驱动 |
| Gobo_InterludeCRI / Spot Light_Gobo_InterludeCRI_B | GroupTrack | 7744 | — | 0 | 0 | — | 原生主轴驱动 |
| Gobo_InterludeCRI / Spot Light_Gobo_InterludeCRI_B / Animation Track | AnimationTrack | 7442 | Spot Light_Gobo_InterludeCRI_B | 0 | 0 | 174 | 原生主轴驱动 |
| Gobo_InterludeCRI / Spot Light_Gobo_InterludeCRI_B / Animation Track / int | AnimationTrack | 7903 | — | 5 | 0 | — | 原生主轴驱动 |
| Gobo_InterludeCRI / Spot Light_Gobo_InterludeCRI_B / Animation Track | AnimationTrack | 7454 | Spot Light_Gobo_InterludeCRI_B_02 | 0 | 0 | 171 | 原生主轴驱动 |
| Gobo_InterludeCRI / Spot Light_Gobo_InterludeCRI_B / Animation Track / int | AnimationTrack | 7799 | — | 3 | 0 | — | 原生主轴驱动 |
| Gobo_InterludeCRI / Spot Light_Gobo_InterludeCRI_B / Animation Track | AnimationTrack | 7429 | Spot Light_Gobo_InterludeCRI_B_03 | 0 | 0 | 165 | 原生主轴驱动 |
| Gobo_InterludeCRI / Spot Light_Gobo_InterludeCRI_B / Animation Track / int | AnimationTrack | 7732 | — | 3 | 0 | — | 原生主轴驱动 |
| Gobo_InterludeCRI / Eye-Cut | GroupTrack | 7948 | — | 0 | 0 | — | 原生主轴驱动 |
| Gobo_InterludeCRI / Eye-Cut / Animation Track | AnimationTrack | 7438 | Spot Light_Gobo_Eye-Cut | 0 | 0 | 172 | 原生主轴驱动 |
| Gobo_InterludeCRI / Eye-Cut / Animation Track / int | AnimationTrack | 7914 | — | 9 | 0 | — | 原生主轴驱动 |
| Animation Track (1) | AnimationTrack | 7436 | Spot Light_Gobo_cut-000 | 0 | 0 | 163 | 原生主轴驱动 |
| Animation Track (1) / int | AnimationTrack | 7906 | — | 4 | 0 | — | 原生主轴驱动 |
| Markers | MarkerTrack | 7242 | — | 0 | 74 | — | 原生主轴驱动 |

### Monitor

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Solis Video Player Track | CampusVideoPlayerTrack | 7690 | Video Player | 1 | 0 | — | 原轨保留 |
| Chare_Monitor | GroupTrack | 9534 | — | 0 | 0 | — | 原轨保留 |
| Chare_Monitor / Solis Raw Image Track | CampusTargetImageTrack | 7692 | Center | 1 | 0 | — | 原轨保留 |
| Chare_Monitor / Solis Raw Image Track (1) | CampusTargetImageTrack | 7688 | Left | 1 | 0 | — | 原轨保留 |
| Chare_Monitor / Solis Raw Image Track (2) | CampusTargetImageTrack | 7689 | Right | 1 | 0 | — | 原轨保留 |
| UV | GroupTrack | 9542 | — | 0 | 0 | — | 原轨保留 |
| UV / Animation Track (14) | AnimationTrack | 7693 | Q1 | 0 | 0 | 201 | 原轨保留 |
| UV / Animation Track (14) / img | AnimationTrack | 9550 | — | 23 | 0 | — | 原轨保留 |
| UV / Animation Track (14) / col | AnimationTrack | 9536 | — | 21 | 0 | — | 原轨保留 |
| UV / Animation Track (14) / scale | AnimationTrack | 9551 | — | 19 | 0 | — | 原轨保留 |
| UV / Animation Track (14) / spd | AnimationTrack | 9532 | — | 20 | 0 | — | 原轨保留 |
| UV / Animation Track (14) / offset | AnimationTrack | 9522 | — | 27 | 0 | — | 原轨保留 |
| UV / Animation Track (15) | AnimationTrack | 7696 | Q2 | 0 | 0 | 200 | 原轨保留 |
| UV / Animation Track (15) / img | AnimationTrack | 9526 | — | 63 | 0 | — | 原轨保留 |
| UV / Animation Track (15) / col | AnimationTrack | 9548 | — | 29 | 0 | — | 原轨保留 |
| UV / Animation Track (15) / scale | AnimationTrack | 9538 | — | 20 | 0 | — | 原轨保留 |
| UV / Animation Track (15) / spd | AnimationTrack | 9523 | — | 20 | 0 | — | 原轨保留 |
| UV / Animation Track (15) / offset | AnimationTrack | 9552 | — | 84 | 0 | — | 原轨保留 |
| UV / Animation Track (16) | AnimationTrack | 7695 | R1 | 0 | 0 | 199 | 原轨保留 |
| UV / Animation Track (16) / img | AnimationTrack | 9531 | — | 38 | 0 | — | 原轨保留 |
| UV / Animation Track (16) / col | AnimationTrack | 9528 | — | 27 | 0 | — | 原轨保留 |
| UV / Animation Track (16) / scale | AnimationTrack | 9530 | — | 20 | 0 | — | 原轨保留 |
| UV / Animation Track (16) / spd | AnimationTrack | 9527 | — | 24 | 0 | — | 原轨保留 |
| UV / Animation Track (16) / offset | AnimationTrack | 9535 | — | 106 | 0 | — | 原轨保留 |
| UV / Animation Track (17) | AnimationTrack | 7687 | S1 | 0 | 0 | 203 | 原轨保留 |
| UV / Animation Track (17) / img | AnimationTrack | 9544 | — | 60 | 0 | — | 原轨保留 |
| UV / Animation Track (17) / col | AnimationTrack | 9529 | — | 55 | 0 | — | 原轨保留 |
| UV / Animation Track (17) / scale | AnimationTrack | 9525 | — | 26 | 0 | — | 原轨保留 |
| UV / Animation Track (17) / spd | AnimationTrack | 9549 | — | 21 | 0 | — | 原轨保留 |
| UV / Animation Track (17) / offset | AnimationTrack | 9533 | — | 71 | 0 | — | 原轨保留 |
| UV / Animation Track (18) | AnimationTrack | 7694 | S2 | 0 | 0 | 202 | 原轨保留 |
| UV / Animation Track (18) / img | AnimationTrack | 9541 | — | 32 | 0 | — | 原轨保留 |
| UV / Animation Track (18) / col | AnimationTrack | 9545 | — | 236 | 0 | — | 原轨保留 |
| UV / Animation Track (18) / scale | AnimationTrack | 9546 | — | 28 | 0 | — | 原轨保留 |
| UV / Animation Track (18) / spd | AnimationTrack | 9540 | — | 24 | 0 | — | 原轨保留 |
| UV / Animation Track (18) / offset | AnimationTrack | 9537 | — | 90 | 0 | — | 原轨保留 |
| Markers | MarkerTrack | 7253 | — | 0 | 74 | — | 原轨保留 |

### Environment

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Animation Track | AnimationTrack | 7421 | mdl_env_cmn-parts_live-jsna006-00_movabledice0 Variant | 1 | 0 | — | 原轨保留 |
| Markers | MarkerTrack | 7241 | — | 0 | 74 | — | 原轨保留 |

### Other

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Deco | GroupTrack | 9441 | — | 0 | 0 | — | 原轨保留 |
| Deco / Animation Track | AnimationTrack | 7671 | Deco_00 | 0 | 0 | 193 | 原轨保留 |
| Deco / Animation Track / int | AnimationTrack | 9454 | — | 4 | 0 | — | 原轨保留 |
| Deco / Animation Track (1) | AnimationTrack | 7681 | Deco_01 | 0 | 0 | 194 | 原轨保留 |
| Deco / Animation Track (1) / int | AnimationTrack | 9421 | — | 6 | 0 | — | 原轨保留 |
| Deco / Animation Track (2) | AnimationTrack | 7652 | Deco_02 | 0 | 0 | 198 | 原轨保留 |
| Deco / Animation Track (2) / int | AnimationTrack | 9438 | — | 5 | 0 | — | 原轨保留 |
| Deco / Animation Track (3) | AnimationTrack | 7667 | Deco_03 | 0 | 0 | 196 | 原轨保留 |
| Deco / Animation Track (3) / int | AnimationTrack | 9455 | — | 6 | 0 | — | 原轨保留 |
| Deco / Animation Track (4) | AnimationTrack | 7662 | Deco_04 | 0 | 0 | 195 | 原轨保留 |
| Deco / Animation Track (4) / int | AnimationTrack | 9414 | — | 3 | 0 | — | 原轨保留 |
| Deco / Animation Track (5) | AnimationTrack | 7680 | Deco_05 | 0 | 0 | — | 原轨保留 |
| Deco / Animation Track (5) / int | AnimationTrack | 9470 | — | 4 | 0 | — | 原轨保留 |
| Deco / Animation Track (5) | AnimationTrack | 7675 | Deco_06 | 0 | 0 | — | 原轨保留 |
| Deco / Animation Track (5) / int | AnimationTrack | 9444 | — | 4 | 0 | — | 原轨保留 |
| Deco / Animation Track (4) | AnimationTrack | 7657 | Deco_07 | 0 | 0 | 197 | 原轨保留 |
| Deco / Animation Track (4) / int | AnimationTrack | 9457 | — | 4 | 0 | — | 原轨保留 |
| Deco / Animation Track (4) | AnimationTrack | 7661 | Deco_08 | 0 | 0 | 190 | 原轨保留 |
| Deco / Animation Track (4) / int | AnimationTrack | 9413 | — | 4 | 0 | — | 原轨保留 |
| Deco / Animation Track (5) | AnimationTrack | 7666 | Deco_09 | 0 | 0 | — | 原轨保留 |
| Deco / Animation Track (5) / int | AnimationTrack | 9435 | — | 4 | 0 | — | 原轨保留 |
| Actor | GroupTrack | 9415 | — → 已裁剪 | 0 | 0 | — | 组已拆分 |
| Actor / Animation Track | AnimationTrack | 7660 | VirtualActor_00 → 已裁剪 | 0 | 0 | 192 | 无限动画中的出汗曲线由 Stage 采样 |
| Actor / Animation Track (1) | AnimationTrack | 7674 | — → 已裁剪 | 0 | 0 | — | 源空轨 |
| Actor / Animation Track (2) | AnimationTrack | 7651 | — → 已裁剪 | 0 | 0 | — | 源空轨 |
| Actor / Animation Track (3) | AnimationTrack | 7653 | — → 已裁剪 | 0 | 0 | — | 源空轨 |
| Actor / Animation Track (4) | AnimationTrack | 7655 | — → 已裁剪 | 0 | 0 | — | 源空轨 |
| CRI | GroupTrack | 9420 | — | 0 | 0 | — | 原轨保留 |
| CRI / Campus Cri Video Player Track | CampusCriVideoPlayerTrack | 7669 | mov_live_jsna-006_07 | 1 | 6 | — | 原轨保留 |
| CRI / Campus Cri Video Player Track | CampusCriVideoPlayerTrack | 7679 | mov_live_jsna-006_06 | 1 | 2 | — | 原轨保留 |
| CRI / Campus Cri Video Player Track | CampusCriVideoPlayerTrack | 7668 | mov_live_jsna-006_05 | 1 | 14 | — | 原轨保留 |
| CRI / Campus Cri Video Player Track | CampusCriVideoPlayerTrack | 7676 | mov_live_jsna-006_04 | 1 | 2 | — | 原轨保留 |
| CRI / Campus Cri Video Player Track | CampusCriVideoPlayerTrack | 7659 | mov_live_jsna-006_03 | 1 | 1 | — | 原轨保留 |
| CRI / Campus Cri Video Player Track | CampusCriVideoPlayerTrack | 7670 | mov_live_jsna-006_02 | 1 | 3 | — | 原轨保留 |
| CRI / Campus Cri Video Player Track | CampusCriVideoPlayerTrack | 7664 | mov_live_jsna-006_01 | 1 | 4 | — | 原轨保留 |
| CRI / Campus Cri Video Player Track | CampusCriVideoPlayerTrack | 7656 | mov_live_jsna-006_00 | 1 | 10 | — | 原轨保留 |
| CRI / Animation Track | AnimationTrack | 7673 | Background | 0 | 0 | 191 | 原轨保留 |
| dice | GroupTrack | 9456 | — | 0 | 0 | — | 原轨保留 |
| dice / Activation Track | ActivationTrack | 7677 | mdl_env_cmn-parts_live-jsna006-00_dice0 Variant (1) | 1 | 0 | — | 原轨保留 |
| dice / Activation Track (1) | ActivationTrack | 7672 | mdl_env_cmn-parts_live-jsna006-00_dice1 Variant (1) | 1 | 0 | — | 原轨保留 |
| dice / Activation Track (2) | ActivationTrack | 7678 | mdl_env_cmn-parts_live-jsna006-00_dice2 Variant (1) | 1 | 0 | — | 原轨保留 |
| dice / Activation Track (3) | ActivationTrack | 7663 | mdl_env_cmn-parts_live-jsna006-00_dice3 Variant (1) | 1 | 0 | — | 原轨保留 |
| dice / Activation Track (4) | ActivationTrack | 7650 | mdl_env_cmn-parts_live-jsna006-00_dice4 Variant (1) | 1 | 0 | — | 原轨保留 |
| dice / Activation Track (5) | ActivationTrack | 7654 | mdl_env_cmn-parts_live-jsna006-00_dice5 Variant (1) | 1 | 0 | — | 原轨保留 |
| dice / Activation Track (6) | ActivationTrack | 7649 | mdl_env_cmn-parts_live-jsna006-00_dice6 Variant (1) | 1 | 0 | — | 原轨保留 |
| dice / Activation Track (7) | ActivationTrack | 7658 | mdl_env_cmn-parts_live-jsna006-00_dice7 Variant (1) | 1 | 0 | — | 原轨保留 |
| Markers | MarkerTrack | 7250 | — | 0 | 74 | — | 原轨保留 |

### Subtitle

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Subtitle | CampusSubtitleTrack | 7648 | — | 1 | 0 | — | 63 条原歌词由 Stage 采样 |
| Markers | MarkerTrack | 7249 | — | 0 | 74 | — | 保留在停用 Director |

### Titan

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 01_tap | GroupTrack | 7970 | — | 0 | 0 | — | 原轨保留 |
| 01_tap / Titan Control Track | TitanControlTrack | 7474 | ttn_live_jsna-006_01 | 1 | 0 | — | 原轨保留 |
| 01_tap / Activation Track | ActivationTrack | 7481 | ttn_live_jsna-006_01 | 1 | 0 | — | 原轨保留 |
| 02_triangle | GroupTrack | 7971 | — | 0 | 0 | — | 原轨保留 |
| 02_triangle / Titan Control Track | TitanControlTrack | 7479 | ttn_live_jsna-006_02 | 1 | 0 | — | 原轨保留 |
| 02_triangle / Activation Track (1) | ActivationTrack | 7477 | ttn_live_jsna-006_02 | 1 | 0 | — | 原轨保留 |
| 03_ring | GroupTrack | 7969 | — | 0 | 0 | — | 原轨保留 |
| 03_ring / Titan Control Track | TitanControlTrack | 7482 | ttn_live_jsna_006_03 | 1 | 0 | — | 原轨保留 |
| 03_ring / Activation Track | ActivationTrack | 7476 | ttn_live_jsna_006_03 | 1 | 0 | — | 原轨保留 |
| 03_ring / Titan Control Track (1) | TitanControlTrack | 7475 | ttn_live_jsna-006_04 | 1 | 0 | — | 原轨保留 |
| 03_ring / Activation Track (1) | ActivationTrack | 7480 | ttn_live_jsna-006_04 | 1 | 0 | — | 原轨保留 |
| Markers | MarkerTrack | 7244 | — | 0 | 74 | — | 原轨保留 |

### ttn_live_jsna-006_01

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cirle | GroupTrack | 9399 | — | 0 | 0 | — | Titan 父轴驱动 |
| cirle / Graphic Alpha Track | GraphicAlphaTrack | 7229 | circle_01 | 2 | 0 | — | Titan 父轴驱动 |
| cirle / Scale Track | ScaleTrack | 7641 | circle_01 | 1 | 0 | — | Titan 父轴驱动 |
| Circle Line | GroupTrack | 9400 | — | 0 | 0 | — | Titan 父轴驱动 |
| Circle Line / Graphic Alpha Track (1) | GraphicAlphaTrack | 7230 | circleLine_01 | 2 | 0 | — | Titan 父轴驱动 |
| Circle Line / Scale Track | ScaleTrack | 7643 | circleLine_01 | 1 | 0 | — | Titan 父轴驱动 |
| Circle Line / Circle Round Line Thickness Track | CircleRoundLineThicknessTrack | 7644 | circleLine_01 | 1 | 0 | — | Titan 父轴驱动 |

### ttn_live_jsna-006_02

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 01 | GroupTrack | 7966 | — | 0 | 0 | — | Titan 父轴驱动 |
| 01 / Local Position Track (2) | LocalPositionTrack | 7469 | triange_01 | 2 | 0 | — | Titan 父轴驱动 |
| 01 / Local Rotate Track | LocalRotateTrack | 7466 | triange_01 | 2 | 0 | — | Titan 父轴驱动 |
| 01 / Size Delta Track | SizeDeltaTrack | 7463 | triange_01 | 1 | 0 | — | Titan 父轴驱动 |
| 01 / Campus Canvas Group Alpha Track | CampusCanvasGroupAlphaTrack | 7467 | triange_01 | 1 | 0 | — | Titan 父轴驱动 |
| 02 | GroupTrack | 7963 | — | 0 | 0 | — | Titan 父轴驱动 |
| 02 / Local Position Track (1) | LocalPositionTrack | 7464 | triange_02 | 1 | 0 | — | Titan 父轴驱动 |
| 02 / Local Position Track | LocalPositionTrack | 7470 | triange_02 | 1 | 0 | — | Titan 父轴驱动 |
| 02 / Local Position Track (2) | LocalPositionTrack | 7471 | triange_02 | 1 | 0 | — | Titan 父轴驱动 |
| 02 / Local Rotate Track | LocalRotateTrack | 7465 | triange_02 | 1 | 0 | — | Titan 父轴驱动 |
| 02 / Scale Track | ScaleTrack | 7462 | triange_02 | 1 | 0 | — | Titan 父轴驱动 |
| 02 / Campus Canvas Group Alpha Track | CampusCanvasGroupAlphaTrack | 7472 | triange_02 | 2 | 0 | — | Titan 父轴驱动 |
| Markers | MarkerTrack | 7243 | — | 0 | 0 | — | Titan 父轴驱动 |

### ttn_live_jsna_006_03

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Scale Track | ScaleTrack | 7419 | ring_01 | 1 | 0 | — | Titan 父轴驱动 |
| Circle Round Line Thickness Track | CircleRoundLineThicknessTrack | 7417 | ring_01 | 1 | 0 | — | Titan 父轴驱动 |
| Graphic Alpha Track | GraphicAlphaTrack | 7228 | ring_01 | 2 | 0 | — | Titan 父轴驱动 |

### ttn_live_jsna-006_04

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Scale Track | ScaleTrack | 7684 | circle_01 | 1 | 0 | — | Titan 父轴驱动 |
| Circle Round Line Thickness Track | CircleRoundLineThicknessTrack | 7682 | circle_01 | 1 | 0 | — | Titan 父轴驱动 |

### Mob

| 原轨路径 | 类型 | 源 PathID | 原绑定 → 实装绑定 | 片段 | 标记 | 无限动画 ID | 实装状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Markers | MarkerTrack | 7248 | — | 0 | 74 | — | 保留在停用 Director，只有标记 |


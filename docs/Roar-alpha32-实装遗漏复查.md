# 《Roar》alpha.32 实装遗漏复查

复查对照本机安装包、原生 `tln_live_jsna-006`、摄影会话的 MCP 状态和 Unity Player.log。alpha.32 于 2026-12-01 01:32 启动，01:33:47 挂载成功。挂载后七组导演轨可用，失败轨数为 0，设备接收器已绑定且读到 88 条设备绑定。手机资源已准备，采样崩溃前的 MCP 快照尚未选择演员。实体屏幕的渲染纹理已分配，纹理内容和舞台材质同帧效果仍待核对。

| 项目 | 核对结果 |
| --- | --- |
| 手机道具 | Unity Player.log 先报非 Legacy 动画的采样目标缺 Animator，随后崩溃。安装 DLL 与映射重建 DLL 的 .text 字节完全一致。回退地址 0x908C 对应 `NativeActorProps::Tick` 内调用原生约束 LateUpdate 的返回点，上一层为 StageTick。alpha.33 给道具独立对象添加 Animator，用游戏的 ClearSource、AddSource 和 GetValidSourceCount 管理及确认挂点，替换原来的直接引用字段写入。待实机验证。 |
| 舞台雾 | 实机灯光可用位为 63，已识别六组。50 个 DepthFog 和 74 个 SphereFog 都是 Volume Profile 子资产，m_GameObject 为空。Scene Component 扫描无法发现它们。源 Effect 另有 fog 和 smoke_floor 分组，分别要追实际粒子对象。 |
| 实体屏幕 | 37 条轨、1188 个片段在导入包中启用。视频轨与 Center、Left、Right 三路 RawImage 轨也在，MCP 纹理就绪只表明 RenderTexture 已创建。 |
| 背景视频 | 8 个片段和 42 个源 CRI 同步标记随包保留。Player.log 记录有视频首帧为 0.0333 秒的警告。片段内对齐、倒拖和摄影合成还需要同帧检查。 |
| 镜头与阴影 | 74 个镜头无正值混合时长。镜头接管使用位置、旋转、视野和焦距，对焦走摄影模型和 Volume。原镜头的近裁剪 0.1、远裁剪 1000、镜头偏移 0 和 Dutch 0 在本曲中固定。摄影相机没有整套接管镜头参数。阴影 Feature 和纹理已读回，仍需同帧验证投影与接收。 |
| 原生字幕 | 有 1 个 `CampusSubTitleTimelineAsset`，摄影禁用整个 Subtitle Director。 |
| Titan | 原包有 4 条 Control 轨和 4 条 Activation 轨，包括点击、三角和圆环分组。摄影禁用整个 Director。 |
| Crowd、声音和演员外力 | 本曲 Mob 只有标记，Voice 轨没有片段。BGM 用独立播放器。依赖清单中的《Roar》资产未找到已识别的原生外力组件，不能外推到其他舞台。 |
| 其他舞台 | 实装目录只有《Roar》一个 performance.json，通用舞台库中的其他场景还需逐个做原生演出资产与绑定清单。 |

数据见 `build/roar-performance/installed-stage-comparison-alpha32.json` 和 `build/roar-performance/native-import-report.json`。alpha.33 的 DLL 和面板已构建，面板集成检查通过，当前游戏安装仍是 alpha.32。

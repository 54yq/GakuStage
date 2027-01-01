

# GakuStage 来源与许可

项目代码采用 AGPL-3.0-only。对应源码和构建脚本见 https://github.com/54yq/GakuStage/releases 中与安装包同版本的标签。下列组件保留各自授权。安装后在 GakuStage/licenses 下按原路径查阅全文。

| 来源 | 用途和授权 |
|---|---|
| https://github.com/crested-ezios/GakuMotion | 插件接口与轨道实现，MIT，见 include/GakuMotion-LICENSE.txt |
| https://github.com/crested-ezios/GakuBurstBridge | 早期桥接接口，MIT，基线和声明见 include/burst-bridge/NOTICE 和 LICENSE |
| https://github.com/54yq/GakuActors | camera-core/src/host 相机输入及窗口查找改编，GPLv3，见 src/CameraInput-LICENSE.txt。与 AGPLv3 代码按双方第 13 条组合 |
| https://github.com/facebook/react | React、React DOM、Scheduler，MIT，版本见 package-lock.json，全文见 licenses 下对应组件目录 |
| ScreenshotManager Contributors | StagePhoto 使用 include/ScreenshotManager/WicImageWriter.hpp，MIT，见同目录 LICENSE |
| VideoExporter Contributors | StageMovie 改编 include/VideoExporter/FfmpegPipeline.hpp，MIT，见同目录 LICENSE |
| NVIDIA | nvEncodeAPI.h 头文件许可见 licenses/NVIDIA.txt，不涵盖驱动或 SDK 其他内容 |
| GakuLoader Contributors · https://github.com/Gaku-Mod-Tools/GakuLoader/tree/v1.2.2 | 更新流程参考 src/UpdateStaging.hpp、src/UpdateStaging.cpp 与 src/Main.cpp 中的 gakuloader-staging/1 文件格式和启动顺序。Stage 独立实现下载与队列写入，仅调用已安装宿主的标准更新流程，未复制或分发 Loader 或更新器代码。上游 GPL-3.0 和插件例外见上游仓库。 |
| GakuLoader Contributors · https://github.com/Gaku-Mod-Tools/GakuLoader/tree/2d8a1bd86e333110b439ccdfae220b9e84896c81/include | GakuSwingPhysics.h、GakuSwingPolicy.h 公共 ABI 头文件，保留接口，MIT 全文见 licenses/GakuLoader-API-MIT.txt。Stage 独立实现宿主调用和优先级管理 |
| chinosk、Abstergo_Ezios 与 gkms-localify-dmm 贡献者 · https://gitee.com/Abstergo_Ezios/gkms-localify-dmm/tree/c5b5f314c8974cefa40ce823795756f32945b2c2 | 3.6.3+gaku.1 及本机 2026-12-15 Stage 修正版的 src/GakumasLocalify/SwingPhysicsFix.cpp、SwingOutput.cpp/.hpp、StageSwingScope.hpp。2026-12-20 移植到 src/swing，改用 Stage 元数据和 Loader 生命周期，仅保留舞台固定步进、插值、绑定修复和入口识别。GPLv3 代码按第 13 条与 AGPLv3 组合，原许可见 licenses/Localify-GPL.txt |

Python、压缩库、FFmpeg 和 vgmstream 按实际随包版本使用各工具目录中的独立许可。游戏资源不属于项目授权范围。

## 2026-12-20 · 2.0.7 考试舞台与配乐

参考 [vertesan/gakumasu-diff](https://github.com/vertesan/gakumasu-diff) 中 ProduceGroup、ProduceStepAuditionMotion、ProduceStepAuditionCharacterBgm 的模式、动作及配乐对应事实，具体文件版本见 [考试舞台资源核对](docs/考试舞台资源.md)。本地脚本独立实现，未复制其程序或分发原表。游戏资源仅供本机核对，本次不随源码分发。

## 2026-12-21 · 2.0.9 考试音源与首次绑定

本地准备脚本 tools/prepare_exam_music.py 调用 [vgmstream 团队的 CLI](https://github.com/vgmstream/vgmstream/releases/tag/r2117) r2117，读取本机 AWB 流。使用原工具，未修改或复制其源码。CLI 与本地解码音频均不随本次代码分发。原版权与许可见工具目录 COPYING。

## 2026-12-26 · Motion 的可选拍摄接口

GakuStage 与 [GakuMotion](https://github.com/crested-ezios/GakuMotion) 共用新定义的 MIT 接口头文件 `include/GakuStageCapture.h`，接口版本为 `gakustage.capture/v1`。Stage 独立提供窗口捕获和录像会话，Motion 仅作为可选客户端。沿用上表中的 GakuLoader 接口、ScreenshotManager 写图组件、VideoExporter 编码组件和既有 FFmpeg 配置，未引入新的外部插件或移植 Motion 播放器代码。

新增 `gakustage.capture/v2`。与 [54yq/GakuMotion](https://github.com/54yq/GakuMotion) 的 85128f5 基线共同扩展上述 MIT 头文件。Stage 只接收临时渲染纹理和标准 PCM WAV，沿用现有采集与封装代码。音频格式按 Motion 已有的 `deps/GakuAudio/src/GakuAudioEngine.hpp` 输出校验，未复制其实现，也未增加二进制依赖。

Stage 2.2.0 的 `include/GakuStageCapture.h` 由 54yq 在 Stage 与 Motion 两端共同维护，沿用 MIT。Stage 的窗口拍摄、净画面与离线拍摄、连续预演分别见 9d64b23、04f83ed、870fc89。Motion 的对应开发版本分别为 85128f5、85fe2a1、46d9edb。两端仅共享上述头文件，不链接对方的插件。

## 2.2.0 · 外部模型大小查询

由 54yq 在 [GakuActors 1.2.0](https://github.com/54yq/GakuActors/tree/v1.2.0) 和 GakuStage 2.2.0 共用的 `include/GakuActorsModelScale.h` 定义了 `gakuactors.model-scale/v1`，两端文件一致。该头文件采用项目的 AGPL-3.0-only 许可。Stage 通过 GakuLoader 向可选的 Actors 插件查询外部模型基础倍率，自行实现舞台角色位的调节和还原，未引入模型、转换器或 Actors 二进制文件。

## 可选的本地歌词数据

chinosk6 与 GakumasTranslationData 贡献者，https://github.com/chinosk6/GakumasTranslationData/releases/tag/v2.3.78 。以 GakumasTranslationData.zip 中 local-files/genericTrans/genericTrans/lyrics/srt_*.json 验证兼容性。src/LocalifyLyrics.hpp 独立实现格式读取，通过本机 Localify 的 resource-index.json 选择用户已安装的资源。未引入仓库代码，未取得新增歌词包的再分发授权，下载包与对比明细不随 Stage 发布。

### 2026-12-26 外部材质开发工具

`tools/build_external_gloss.py` 延续原有离线流程，使用 K0lb3 的 [UnityPy 1.25.4](https://github.com/K0lb3/UnityPy)（MIT）和 python-lz4 贡献者的 [lz4 4.4.5](https://github.com/python-lz4/python-lz4)（BSD）公开接口读写序列化对象和压缩块。开发用 Python 包未随插件分发。脚本以本机旧版 Meni 场景及预制体为输入，版本由脚本中的两个 SHA-256 固定，复用既有 ExternalStageStatic 顶点程序与 Unity 材质结构。`tools/ExternalFloor.hlsl` 由 Stage 实现像素计算，生成的 `src/ExternalReflection.inl` 仅含双层辅助资源，不含舞台网格、贴图、音频或动作。原舞台包与制作素材需自行提供，发布规则继续排除 ExternalStage。未引入第三方灯光或资源管理插件。

辅助材质的源程序为 54yq 的 GakuMotion 外部舞台实验在 Unity 6000.0.77f1 下自编的 [ExternalStageStatic.shader](tools/ExternalStageStatic.shader) 和 [ExternalStageAdditive.shader](tools/ExternalStageAdditive.shader)。Stage 2.2.0 收录这两份项目源码，沿用项目许可。前者提供顶点程序，后者仅提供透明队列和混合状态。Unity 编辑器提供 `UnityCG.cginc`，本仓库未复制该头文件。编译后的辅助层只含自编着色器与材质。正常构建直接使用 `src/ExternalReflection.inl`，无需外部舞台包。核验时可在 Windows 上对脚本指定哈希的本机 Unity 输出运行 `python tools/build_external_gloss.py SCENE.bundle PREFAB.bundle OUTPUT_DIR`，对照生成的 `ExternalReflection.inl`。

### 原生人物绑定核查

2026-12-27 仅作行为对照。参考 storyxy3 的 [Gakumas-3D，提交 31219a1](https://github.com/storyxy3/Gakumas-3D/tree/31219a1bfccfc03b303a3a43febfd7776cea13da) 中的 `README.md`、`Packages/campus-submodule.Runtime/Runtime/Campus.Common.Live/CampusLiveBinder.cs`、`Packages/campus-submodule.Runtime/Runtime/Campus.Common/CampusVirtualActorController.cs` 以及 `Packages/vl-unity.Runtime/Runtime/VL/` 下的 `VLVirtualActorController.cs`、`VLVirtualActorController_1.cs`。该项目为 Android 版本的独立重建，核对初始化、动作轨道与虚拟挂点的职责划分。未确认通用代码许可，未复制、移植、修改、链接或分发其源代码或资源。Windows 侧结论以本机已有记录和文件为依据。

### 离线口型开发工具

tools/vocal_mouth.py 独立实现，调用本机解包环境的 [NumPy 2.0.2](https://github.com/numpy/numpy/tree/v2.0.2)（NumPy Developers，BSD-3-Clause，数组与频谱计算）和 [UnityPy 1.25.4](https://github.com/K0lb3/UnityPy)（K0lb3，MIT，读取本地 Unity 包）公开 Python 接口。未移植或修改上游源码，开发依赖和游戏音频不随插件分发。

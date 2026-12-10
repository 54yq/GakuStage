<p align="center"><img src="docs/icon.svg" width="84" height="84" alt="GakuStage 图标"></p>
<h1 align="center">GakuStage</h1>
<p align="center">《学园偶像大师》摄影模式的 3D Live 舞台插件 · Windows x64 · GakuLoader</p>

GakuStage 可以在摄影模式中接入游戏内置 Live 舞台或自定义舞台。你可以用原 Live 的动作、站位、镜头和舞台轨道排演，也可以换人、切换音源或用自由视角重新取景。

## 下载与安装

1. 安装 Windows x64 版 GakuLoader，再完全退出游戏。GakuLoader 负责发现并加载 GakuStage。[下载 GakuLoader](https://github.com/Gaku-Mod-Tools/GakuLoader/releases/latest)
2. 如需内置 Live，先下载全量资源的 .001 和 .002，放在同一目录，用 7-Zip 打开 .001 并解压到游戏的 GakuLoader/plugins/。已安装这套全量资源的用户可以直接升级极简包。[全量资源与适用版本](https://github.com/54yq/GakuStage-Assets/releases/tag/v1.2.5)
3. 将 GakuStage-v1.3.6-minimal.zip 解压到同一目录并覆盖同名文件。极简包包含插件、面板、外部舞台示例和本次更新所需的资源补丁。[GakuStage v1.3.6](https://github.com/54yq/GakuStage/releases/tag/v1.3.6)
4. 启动游戏并进入摄影模式，在 GakuLoader 中打开 **GakuStage**，从舞台库接入舞台。

从旧布局升级的用户请先按下方说明迁移。全量资源提供演出时间轴、配置和封面。接入时发现缺少游戏原生依赖，GakuStage 会调用游戏的下载器补齐。

```text
GakuLoader/
├── plugins/
│   ├── GakuStage.dll
│   └── GakuStage/
│       ├── UI/
│       ├── Assets/
│       ├── ExternalStage/
│       └── NativeAudio.json
└── Configs/
    └── gakustage/
        └── SubtitleStyle.json
```

### 从旧布局升级

1. 完全退出游戏。先下载新版极简插件包和所需的新版资源包。
2. 将 `GakuStage-CleanLegacy.exe` 放到含 `gakumas.exe` 的游戏目录或其任意子目录。运行后核对显示的游戏路径和处理清单，再输入 `DELETE`。只查看清单时，可运行 `GakuStage-CleanLegacy.exe --list`。
3. 用新版包重新安装。清理工具会迁移旧字幕设置和 `GakuStage.ExternalStage/` 中的外部舞台。若曾手动将个人文件存进旧 `GakuStage.Assets/` 或 `GakuStage.UI/`，请在确认前移出这些文件。

自由视角需要提供对应接口的 GakuActors。GakuBurstBridge 提供服装与发束物理联动。演出歌曲优先使用游戏的 Octo 音源。缺少缓存时，插件从游戏资源服务器获取对应版本，校验后写入游戏的 Octo 缓存，由 Unity 加载播放。

## 舞台控制台

- **舞台库**支持分组、搜索和显示资产 ID，可接入内置 Live，也可加载外部 `.bundle` 或 `.unity3d` 舞台。
- **时间轴**支持播放、暂停、逐帧、拖动与循环。面板可显示双语歌词、镜头更新帧率及 Live 出画帧率。
- **演出与站位**可绑定摄影人物、切换表情和口型来源、沿用原站位或调整位置与转向。角色位、道具与出汗等控制项按舞台资源显示。
- **镜头**可使用原 Live 预设镜头及景深，支持镜头倍率、画幅黑边和原背景碰撞隔离。
- **灯光与音频**可单独控制舞台轨道，调节原生灯光、特效、实体屏幕和音频。支持的曲目可切换演唱版本，也可让第一角色位的人物触发音源切换。

## v1.3.6 更新

- **接入时自动补齐舞台资源**。点击「接入当前摄影」后，Stage 会检查所选 Live 的原生依赖。缺少资源时调用游戏下载器并显示进度，下载完成后自动继续接入。
- **改进演唱音源匹配**。优先复用游戏内已有音源，缺少对应演唱版本时尝试下载，资源就绪后接入播放。
- **新增常驻歌词**。在「设置歌词」中启用「常驻叠加歌词」，接入支持歌词的内置 Live 时会自动开启歌词叠加。
- **Live 结束时定格**。常规内置 Live 关闭循环时，演出结束后停在最后一帧。点击「从头播放」可重播。
- **修正《随时随地简简单单》的表情资源和依赖清单**。修正文件已随 v1.3.5 极简包提供。

## 已知问题

- **舞台资源下载失败时，演出可能无法完整载入**。若接入后舞台未显示，或只显示场景、没有时间轴，请在 Issue 附上曲名和对应的 `GakuLoader/Logs/gakuloader.log`。 [问题 #3](https://github.com/54yq/GakuStage/issues/3)
- **全员曲的人物关系轴共用一套固定动作**。各角色目前共用同一套动作曲线，表情仍分别使用各角色自己的曲线。
- **《幸福千层酥》约 70 秒处的聚光灯跟随**。这一段切镜时，三盏聚光灯可能同时转向。
- **部分舞台的灯光还原和性能仍在优化**。个别场景的灯光表现可能与原 Live 有差异，复杂多轨道演出可能出现帧率波动。 [开发记录](docs/GakuStage-1.x-后续能力规划方案.md)

## 源码构建

原生插件使用 MSVC 和 Windows SDK。按本机工具链与 GakuActors 头文件的位置设置 `-PortableVisualStudio` 和 `-ActorsInclude`。前端使用 Node.js、Vite 和 React。

```powershell
.\build.ps1
npm ci
npm run build
```

插件输出到 `build/native/GakuStage.dll`，面板输出到 `build/panel/GakuStage.UI/`。批量资源构建、单曲准备和验收工具位于 `tools/`。

完整 Live 面板从 `data/native-track-catalogs/` 打包已验证的原生轨道清单。该目录保存生成的资源文件，需从完整 Live 构建产物准备。`node tools/build-panel.mjs <输出目录> <单曲清单目录>` 会在完整清单上覆盖指定目录中的同名文件，适合单曲更新。

- [舞台库与控制台设计](docs/舞台库与控制台.md)
- [原生舞台导入与验收](docs/原生舞台导入与验收.md)
- [摄影演出预设](docs/摄影演出预设.md)
- [缓存复用与精简发布](docs/缓存复用与精简发布计划.md)

## 致谢

感谢 GakuLoader 及 GakuMotion 作者 [@crested-ezios](https://github.com/crested-ezios)，以及 [GakuActors](https://github.com/54yq/GakuActors)、[GakuBurstBridge](https://github.com/crested-ezios/GakuBurstBridge) 和 [GakuAutoTools](https://github.com/crested-ezios/GakuAutoTools) 的运行时支持。项目使用 UnityPy 处理离线资产，使用 Vite 与 React 构建界面。随源码分发的 GakuMotion 组件许可见 [GakuMotion-LICENSE.txt](include/GakuMotion-LICENSE.txt)。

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

- 调整《幸福千层酥》70 秒附近三盏聚光灯的跟随方式，避免因切镜同时转向。

## v1.2.5 更新

- 将面板、舞台、外部舞台和音源索引归入 `plugins/GakuStage/`。字幕设置保存在 `GakuLoader/Configs/gakustage/`。旧版用户可用随发布提供的清理工具迁移设置和自定义舞台。
- 全量资源合并成一套两卷，包含原补充内容，并移除旧歌曲资源包和停用音轨引用的歌曲依赖。

- 内置 Live 自动匹配演唱版本。缺少歌曲缓存时下载原始 Octo 音源，校验后写入游戏缓存，由 Unity 播放。已有缓存直接复用。
- 更新摄影歌词的初始样式，原文和中文均为 42 号字、全宽居中，中文译文默认字间距为 2。样式面板支持字间距、行间距和投影垂直偏移。

## v1.2.3 更新

- 《我要说了哦。》的原舞台入口使用修复后的换人演出，2 号位接续原生动作，四段镜头保留原生身高校正。
- 2 号位可在「人物表现微调」启用特殊掉落道具，并按资源代号切换四套模型。
- 摄影歌词支持分别调整原文和中文样式，包括投影和描边。选中垂直位置后，可用上下移按钮或方向键按 0.5 个百分点微调。

## v1.2.0 更新

- 舞台库增加独立舞台、结局舞台和组合曲分类，可显示资产 ID。
- H.I.F. 主舞台新增灯光和角色动作，选拔赛主舞台加入独立演出配置。
- 演出控制增加各角色位的站位微调和出汗开关，并调整角色比例适配。
- 扩充原生轨道清单，加入出汗轨道，并更新摄影画面的歌词叠加和字幕字体。

## v1.1.2 更新

- 「绑定摄影角色」在选项右侧标出已占角色位。选中其他位的人物时，双方直接互换。从空位选中已占位人物时，该人物移入空位。
- 开启自由视角前先释放当前场景预设镜头。关闭自由视角后，原先启用的预设镜头按当前演出进度接回。
- 自由视角按钮固定六字单行，切换时收起临时接入提示。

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

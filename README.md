<p align="center"><img src="docs/icon.svg" width="84" height="84" alt="GakuStage 图标"></p>
<h1 align="center">GakuStage</h1>
<p align="center">《学园偶像大师》摄影模式的 3D Live 舞台插件 · Windows x64 · GakuLoader</p>

GakuStage 可以在摄影模式中接入游戏内置 Live 舞台或自定义舞台。你可以用原 Live 的动作、站位、镜头和舞台轨道排演，也可以换人、切换音源或用自由视角重新取景。

## 下载与安装

1. 安装 Windows x64 版 GakuLoader，退出游戏。
2. 下载 `GakuStage-v1.2.3-minimal.zip`，把包内文件解压到游戏的 `GakuLoader/plugins/`。极简实例含插件、控制面板、基础依赖索引和外部舞台示例《Meni Shuki Rush》。[GakuStage v1.2.3](https://github.com/54yq/GakuStage/releases/tag/v1.2.3)
3. 如需内置 Live 演出，先解压 1.2.3 基础资源包，再将同版本补充包解压到同一个 `plugins/` 目录并覆盖同名文件。全量包已包含另外两组的曲目。已有 1.2.0 基础资源包的用户可直接叠加补充包。[1.2.3 完整资源与补充包](https://github.com/54yq/GakuStage-Assets/releases/tag/v1.2.3)
4. 启动游戏并进入摄影模式，在 GakuLoader 中打开 **GakuStage**，从舞台库接入舞台。

| 资源包 | 内容 |
| --- | --- |
| `assets-full` | 全量曲库 |
| `assets-all-live` | 全员 Live |
| `assets-solo-unit` | 个人曲、小队曲及其余内置舞台 |

分卷包需要下载同一组的全部分卷，放到一个目录后用 7-Zip 打开 `.001` 解压。资源包包含相应曲目的演出时间轴、配置和封面，部分原生依赖继续从游戏本地 Octo 缓存加载。

```text
GakuLoader/plugins/
├── GakuStage.dll
├── GakuStage.UI/
├── GakuStage.Assets/
├── GakuStage.ExternalStage/
└── GakuStage.AudioCache.example.json
```

自由视角需要提供对应接口的 GakuActors。GakuBurstBridge 提供服装与发束物理联动。按需音频解码需要本机的 Python、音频处理脚本与资源目录数据库，示例配置中的路径需按本机环境填写，再另存为 `GakuStage.AudioCache.json`。

## 舞台控制台

- **舞台库**支持分组、搜索和显示资产 ID，可接入内置 Live，也可加载外部 `.bundle` 或 `.unity3d` 舞台。
- **时间轴**支持播放、暂停、逐帧、拖动与循环。面板可显示双语歌词、镜头更新帧率及 Live 出画帧率。
- **演出与站位**可绑定摄影人物、切换表情和口型来源、沿用原站位或调整位置与转向。角色位、道具与出汗等控制项按舞台资源显示。
- **镜头**可使用原 Live 预设镜头及景深，支持镜头倍率、画幅黑边和原背景碰撞隔离。
- **灯光与音频**可单独控制舞台轨道，调节原生灯光、特效、实体屏幕和音频。支持的曲目可切换演唱版本，也可让第一角色位的人物触发音源切换。

## v1.2.3 更新

- 《我要说了哦。》的原舞台入口使用修复后的换人演出，2 号位接续原生动作，四段镜头保留原生身高校正。
- 2 号位可在「人物表现微调」启用特殊掉落道具，并按资源代号切换四套模型。
- 摄影歌词支持分别调整原文和中文样式，包括投影和描边。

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

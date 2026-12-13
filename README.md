<p align="center"><img src="docs/icon.svg" width="84" height="84" alt="GakuStage 图标"></p>
<h1 align="center">GakuStage</h1>
<p align="center">《学园偶像大师》摄影模式的 3D Live 舞台插件 · Windows x64 · GakuLoader</p>

GakuStage 可以在摄影模式中接入游戏内置 Live 舞台或自定义舞台。你可以用原 Live 的动作、站位、镜头和舞台轨道排演，也可以换人、切换音源或用自由视角重新取景。

### 外部演出包（开发版）

在摄影的「外部舞台」页导入解包目录中的 `stage.json`，点击「播放整套演出」。分轨动作、镜头与音频、场景自带的 Unity 时间轴以及独立 Stage 演出配置均有对应入口。详见[外部演出包目录、转换与清单示例](docs/外部演出包.md)。

## 下载与安装

1. 安装 Windows x64 版 GakuLoader，再完全退出游戏。GakuLoader 负责发现并加载 GakuStage。[下载 GakuLoader](https://github.com/Gaku-Mod-Tools/GakuLoader/releases/latest)
2. 下载 [1.5.0 极简包](https://github.com/54yq/GakuStage/releases/download/v1.5.0/GakuStage-v1.5.0-minimal.zip)，解压到游戏的 `GakuLoader/plugins/`。从 1.4.0 升级时直接覆盖同名文件。无需另装 1.4.0 全量资源或 Python。
3. 启动时插件自动检查旧资源。有可清理的副本时会显示数量和预计释放空间，确认后才会删除。自定义舞台、个人设置和游戏缓存会保留。
4. 启动游戏并进入摄影模式，在 GakuLoader 中打开 **GakuStage**，从舞台库接入舞台。

如需载入额外人物，可同时安装 [GakuActors](https://github.com/54yq/GakuActors)。在摄影模式中通过 GakuActors 载入人物后，可在 GakuStage 的「绑定摄影角色」中将其分配到演出角色位。

从 1.2 或 1.3 升级的用户请先按下方说明运行卸载工具。极简包包含资源库、封面、外部舞台示例和时间轴差分。接入时发现缺少游戏原生依赖，GakuStage 会调用游戏的下载器补齐。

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

### 从 1.2、1.3 升级至 1.5.0

1. 完全退出游戏。先下载新版极简包。
2. 下载 [GakuStage-CleanLegacy.exe](https://github.com/54yq/GakuStage/releases/download/v1.5.0/GakuStage-CleanLegacy.exe)，放到含 `gakumas.exe` 的游戏目录或其任意子目录。运行后核对显示的游戏路径和处理清单，再输入 `DELETE`。只查看清单时，可运行 `GakuStage-CleanLegacy.exe --list`。
3. 用新版包重新安装。1.5.0 随附的工具会将 1.2 平铺布局和 1.3 子目录布局中的插件、标准资源及插件缓存移到 `GakuLoader/GakuStage-UpgradeBackup/`。工具保留现有外部舞台、配置和游戏原生 Octo 缓存，并将旧布局的外部舞台及字幕设置迁移到现行目录。确认新版本运行正常后，可自行删除备份中不再需要的旧版资源。

自由视角可单独使用，需要支持相机控制接口的 GakuLoader。与新版 GakuActors 一起使用时，后开启的一方直接接管镜头。关闭自由视角后，Stage 会恢复此前启用的预设镜头。内置和外置舞台均由 Stage 按演出时间推进游戏原生发束和衣物物理，播放与姿势诊断均无需安装 GakuBurstBridge。演出歌曲优先使用游戏的 Octo 音源。缺少缓存时，插件从游戏资源服务器获取对应版本，校验后写入游戏的 Octo 缓存，由 Unity 加载播放。

## 舞台控制台

- **舞台库**支持分组、搜索和显示资产 ID，可接入内置 Live，也可加载外部 `.bundle` 或 `.unity3d` 舞台。
- **时间轴**支持播放、暂停、逐帧、拖动与循环。面板可显示双语歌词、镜头更新帧率及 Live 出画帧率。
- **演出与站位**可绑定摄影人物、切换表情和口型来源、沿用原站位或调整位置与转向。角色位、道具与出汗等控制项按舞台资源显示。
- **镜头**可使用原 Live 预设镜头及景深，支持镜头倍率、画幅黑边和原背景碰撞隔离。
- 进入舞台后，Stage 自动隔离摄影场景的灯光、反射和后处理，按舞台切换烘焙光照探针。没有探针的舞台不继承摄影场景的探针。退出舞台后恢复摄影环境。
- **灯光与音频**可单独控制舞台轨道，调节原生灯光、特效、实体屏幕和音频。支持的曲目可切换演唱版本，也可让第一角色位的人物触发音源切换。

## v1.5.0 更新

1.x 系列最终版。稳定版源码保留在 `main`，后续开发转入 [2.0 分支](https://github.com/54yq/GakuStage/tree/2.0)。

- 按需读取压缩资源库，在内存中还原演出时间轴。首次使用缺少游戏缓存时需要联网。
- 启动时检查重复配置、索引和可重建的旧资源，删除前再次核对文件。也可从面板手动检查。
- 自由视角可独立使用，新增外部演出包入口，调整舞台控制台和歌词编辑界面。

## v1.4.0 更新

- 接入发现缺件时自动运行全量缓存检查。下载并校验后交由游戏原生 Octo 入库，完成后继续接入。右下角只在修复时显示通知，下载开始后显示进度。
- 修正摄影结束时的线程调用。换音源在游戏线程执行，可接续当前播放进度，暂停时换源会保持暂停。
- 预设镜头和人物共用演出时间轴逐帧更新。背景影片保留原生时钟，并适配当前游戏的影片初始化。
- 卸载还原成功后返回舞台库。版本号尚未返回时，版本徽标显示「加载中」。

## v1.3.7 更新

- 内部舞台页新增「检查并补齐游戏缓存」。按演出依赖清单校验游戏 Octo 缓存，只补齐缺失或校验失败的资源。下载内容通过校验后写回游戏缓存。
- 演出预设加载失败时可点击「补齐并重试」。补齐后自动重新接入同一舞台和演出版本。进度通知可关闭，补齐会在后台继续。
- 修正演出绑定遗漏已加载共享资源包的问题。舞台和演出可以复用同一包，卸载演出时释放借用引用。

## 已知问题

- **舞台资源下载失败时，演出可能无法完整载入**。若接入后舞台未显示，或只显示场景、没有时间轴，可先检查并补齐游戏缓存。若仍失败，请在 Issue 附上曲名和对应的 `GakuLoader/Logs/gakuloader.log`。 [问题 #3](https://github.com/54yq/GakuStage/issues/3)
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

感谢 GakuLoader 及 GakuMotion 作者 [@crested-ezios](https://github.com/crested-ezios)，以及 [GakuActors](https://github.com/54yq/GakuActors)和 [GakuAutoTools](https://github.com/crested-ezios/GakuAutoTools) 的运行时支持。感谢 [GakuBurstBridge](https://github.com/crested-ezios/GakuBurstBridge) 对早期版本的支持。项目使用 UnityPy 处理离线资产，使用 Vite 与 React 构建界面。随源码分发的 GakuMotion 组件许可见 [GakuMotion-LICENSE.txt](include/GakuMotion-LICENSE.txt)。

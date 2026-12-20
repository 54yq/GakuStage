<p align="center"><img src="docs/icon.svg" width="84" height="84" alt="GakuStage 图标"></p>
<h1 align="center">GakuStage</h1>
<p align="center">《学园偶像大师》摄影模式的 3D Live 舞台插件 · Windows x64 · GakuLoader</p>
<p align="center">
  <a href="https://github.com/54yq/GakuStage/releases/tag/v2.0.5"><img alt="GakuStage v2.0.5" src="https://img.shields.io/badge/GakuStage-v2.0.5-5277d7"></a>
  <img alt="Windows x64" src="https://img.shields.io/badge/Windows-x64-2476b9">
  <img alt="Native Live" src="https://img.shields.io/badge/Live-Native-7662bd">
  <a href="https://www.bilibili.com/video/BV1d4UFzeEjk/"><img alt="4K 120 FPS" src="https://img.shields.io/badge/4K-120%20FPS-ce568c"></a>
</p>
<p align="center">
  <a href="https://github.com/54yq/GakuStage/releases/download/v2.0.5/GakuStage-v2.0.5-minimal.zip"><b>下载 2.0.5 精简包 · 262 MiB</b></a> ·
  <a href="#下载与安装">安装与升级</a> · <a href="docs/安装实例.md">安装实例</a> · <a href="#第一次播放-live">快速上手</a> · <a href="#考试舞台与结局舞台">考试与结局</a> · <a href="#拍摄与输出">拍摄教程</a> · <a href="https://github.com/54yq/GakuStage/releases/tag/v2.0.5">更新说明</a>
</p>

GakuStage 让你在摄影模式里重新排演一场 Live。你可以保留原曲的运镜、站位和舞台效果，只换一位演唱者；也可以停在喜欢的动作上，绕到舞台侧面重新构图，拍一张照片，或把整首演出导出成带双语歌词的 MV。

<h3 align="center">4K 120 FPS 成片展示</h3>
<table align="center">
  <tr>
    <td align="center" width="50%"><a href="https://www.bilibili.com/video/BV1d4UFzeEjk/"><img src="https://i2.hdslb.com/bfs/archive/00612acd2bcaa6725781141ee9d6676f67df6e73.jpg" width="400" alt="CHINA「理论武装」"><br><b>▶ CHINA「理论武装」</b></a></td>
    <td align="center" width="50%"><a href="https://www.bilibili.com/video/BV1NGUwzXEza/"><img src="https://i1.hdslb.com/bfs/archive/8ed91512378842727c8b9cd79b96535262fb9df4.jpg" width="400" alt="秦谷美铃「海奏ララバイ」"><br><b>▶ 秦谷美铃「海奏ララバイ」</b></a></td>
  </tr>
</table>
<p align="center"><sub>点击封面前往哔哩哔哩。实际可选清晰度与帧率以播放器显示为准。</sub></p>

## 走进 GakuStage 2.0

### 让原曲带着舞台一起演出

2.0 以游戏原生 Live 为播放基础。人物动作、表情与口型、镜头切换、灯光、特效和舞台屏幕跟随演出进度。想看清一次转身时发梢和裙摆的变化，可以在时间轴上来回定位，保留原曲风场，再切换机位观察。

- **舞台库**　按全员、角色个人曲、组合曲、考试舞台或结局舞台浏览。支持搜索曲名、角色或 ID，在封面网格和列表间切换，也可以只看收藏。
- **多人排演**　将摄影角色分配到不同角色位。先沿用原曲队形，再按需要调整左右、高度、前后和转向。换人后仍可还原站位。
- **演唱版本**　支持换唱的曲目可以单独选音源，也可以让选人操作自动切换演唱者。表情和口型来源可按演出提供的选项调整。
- **舞台效果**　按曲目查看灯光、特效、实体屏幕等轨道。拍人物特写时，可以单独关闭影响构图的效果，保留其他舞台演出。

### 考试舞台与结局舞台

以下分区适用于 2.0.9 开发版。上方的 2.0.5 下载包仍使用旧分区。

- **考试舞台**　进入摄影模式，打开 **舞台库 → 内置舞台 → 考试舞台**。在「初」、NIA 和 H.I.F 共 7 个入口中选择场地，先选配乐再载入。到控制台绑定摄影角色，选择循环动作 A–D 和站位，可开启自由视角。中庭默认无配乐。载入后在控制台的音源下拉框切换 15 首考试配乐或选择「无配乐」，无需卸载。详见 [考试舞台、站位与配乐对照](docs/考试舞台资源.md)。
- **结局舞台**　选择曲目和结局版本，按原演出加载角色动作、歌曲和镜头。例如《Campus mode!!》结局 01 和 NIA 可共用场景，但选择结局会播放歌曲演出。结局菜单不再提供单独载入场景的选项。

### 从原曲镜头切到自己的机位

预设镜头适合完整欣赏原曲的构图和景深。自由视角适合拍侧面、近景，或跟随原镜头以外的成员。控制台支持逐帧、拖动和循环播放，时间轴旁分别显示镜头更新帧率与 Live 出画帧率。

在 **帧率与画质** 中，可以调整帧率上限、抗锯齿、SSAA 超采样或 FSR 1.0。角色物理可查看实际采样频率，风场可选原曲、关闭或自定义。第一次播放建议保留原曲设置，等机位确定后再比较画质选项。

从 2.0.3 起，只装 GakuLoader 和 Stage 即可使用舞台摆动物理。打开 **帧率与画质 → 角色物理** 查看当前控制方式。自动模式按 60 Hz 计算，可单独开关插值。固定模式可设 15–240 Hz。跳转预热开启时，正常短帧跳转会额外计算 3 步。选择原生模式可交回游戏步进。

同时启用 Localify 时，Stage 会提示控制方式，优先对已绑定的舞台角色应用 Stage 设置，不改写 Localify 配置。卸载舞台会释放控制。如果提示协调失败，说明当前插件组合无法安全共享物理入口，Stage 不会重复计算。请检查 Loader 和物理插件版本。

### 照片、实时录像与离线成片

**拍摄** 页可以预览并保存同一帧的原图，也能按时间区间录像。离线导出支持 60 / 120 FPS，可用 4K 输出，并直接使用当前演唱版本的歌曲原声。歌词、黑边和声音来源可以按成片用途选择。导出文件名会标明视频编码格式和编码后端，方便比较不同设置。

## 下载与安装

**[下载 GakuStage 2.0.5 精简包](https://github.com/54yq/GakuStage/releases/download/v2.0.5/GakuStage-v2.0.5-minimal.zip)** · [旧目录清理工具](https://github.com/54yq/GakuStage/releases/download/v2.0.5/GakuStage-CleanLegacy.exe)

### 第一次安装

先完全退出游戏。在 DMM 版游戏目录找到 `gakumas.exe`，以它所在的文件夹为游戏根目录。下面两个压缩包的解压位置不同。

| 下载内容 | 放置位置 | 完成后检查 |
| --- | --- | --- |
| [GakuLoader Windows x64](https://github.com/Gaku-Mod-Tools/GakuLoader/releases/latest) | 游戏根目录 | `version.dll`、`WebView2Loader.dll` 与 `gakumas.exe` 同级 |
| 上方的 `GakuStage-v2.0.5-minimal.zip` | 游戏根目录下的 `GakuLoader\plugins\`，没有就新建 | `GakuStage.dll` 与整个 `GakuStage` 文件夹同级 |

请下载 Release 的 **Assets** 中带有 `minimal.zip` 的文件。GitHub 自动生成的 `Source code` 只供开发使用。解压后保留全部文件，目录应如下所示（仅列出部分内容）。

```text
游戏目录/
├── gakumas.exe
├── version.dll
├── WebView2Loader.dll
└── GakuLoader/
    └── plugins/
        ├── GakuStage.dll
        └── GakuStage/
            ├── UI/index.html
            ├── Assets/
            ├── Prepare/
            ├── Tools/
            └── NativeAudio.json
```

从 DMM 启动游戏，按 **F1** 打开 GakuLoader，确认能看到 **GakuStage 2.0.5**。进入摄影模式后打开 **舞台库 → 内置舞台**，选一首歌，点击 **载入舞台**。首次准备需要联网补齐缺失资源。精简包已带原声解码、视频编码及资源准备工具，无需另装 Python 或 FFmpeg。播放内置 Live 无需先安装或升级 GakuMotion。

[按实际路径一步步安装、试播和排错](docs/安装实例.md) · [第一次播放 Live](#第一次播放-live)

### 升级与资源修补

完全退出游戏，备份现有插件、个人配置和自备资源。使用 1.5.0、1.5.1 或 2.0.x 标准目录时，把新版精简包解压到原来的 `GakuLoader\plugins\`，合并文件夹并覆盖同名文件。保留游戏缓存，DLL 和 UI 一起更新。

若仍有独立的 `GakuStage.Assets`、`GakuStage.UI` 或 `GakuStage.ExternalStage` 目录，请先备份，再使用上方旧目录清理工具处理残留，最后解压新版。首次安装或已使用标准目录时跳过清理工具。

在「资源管理」里，选择「当前舞台资源修补」可以重新载入当前或上次加载失败的内置演出。没有选中舞台时按钮为灰色。「全游戏资源修补」会检查全部内置舞台依赖，显示缺失或损坏的资源数量和预计下载总量。点击「确认下载」后才开始补齐，取消不会下载。

### 提示找不到摄影背景怎么办？

请先校验游戏资源完整性，补齐缺失文件，再退出并重新进入摄影模式。Stage 的「全游戏资源修补」只检查内置舞台依赖，可能覆盖不到游戏摄影背景。若仍然失败，请附上载入时间、所选背景和 `gakuloader.log` 中 `PhotographyLayout`、`mount blocked` 附近的日志。

## 第一次播放 Live

第一次使用可先跟着[安装实例](docs/安装实例.md)完成从解压到首次载入的检查。

1. 进入 **舞台库 → 内置舞台**，搜索曲名，选择舞台并接入。第一次加载请等资源检查与音源准备完成。
2. 打开 **控制台**，保留原站位和预设镜头，点击播放。先听一段，确认动作、声音和切镜正常。
3. 拖动时间轴到副歌附近，暂停后用 **后退一帧 / 前进一帧** 找到想拍的表情。需要反复看动作时打开循环播放。
4. 想继续拍摄就切到 **拍摄** 页。结束后点击 **卸载舞台**，返回摄影场景。

### 换人和换唱

例如想听《初》的另一位演唱者，可以先保持舞台和人物不变，在控制台的 **演出音源** 中选择可用版本，等待音源就绪后播放。若显示「固定音源」，当前演出没有可切换的版本。

要让画面中的人物也一起更换，先在摄影模式准备好人物和服装，再用 **绑定摄影角色** 将人物分配给对应角色位。需要额外人物时可配合 [GakuActors](https://github.com/54yq/GakuActors) 使用。希望换人时保留原唱，就关闭「选人时自动切换音源」。

### 自由视角与双语歌词

点击底部 **启用自由视角**，将焦点切回游戏窗口。建议先暂停演出，移动到合适的位置，再继续播放。

| 操作 | 按键 |
| --- | --- |
| 移动 / 转向 | `W A S D` / 方向键 |
| 升高 / 降低 | `空格` / `Ctrl` |
| 调整视野 | `Q` / `E` |
| 切换模式 | `F` |

打开 **歌词 → 歌词样式**，分别设置原文和译文的字体、字号、位置、颜色与描边。找一句较长的歌词预览，避免两行重叠或超出画面。只想腾出控制台空间时，点「收起歌词」即可保留播放控件。要把歌词写进视频，请在拍摄页勾选 **录制歌词**。

## 拍摄与输出

### 保存一张定格照

在 **拍摄 → 照片** 选择画面来源，点击 **取帧预览**。满意后点击 **保存预览原图**，保存的就是预览时抓到的那一帧。也可以用 **复制图片** 直接粘贴到其他应用。想连续抓拍时，使用 **直接截图**。

### 选择录像方式

打开 **拍摄 → 游戏内录**，根据需要选择录制方式。

| 想拍什么 | 录制方式 | 操作要点 |
| --- | --- | --- |
| 自己边操控镜头边拍 | 手动启停 | 想保留窗口界面时选「游戏窗口直录」，只要演出时选「演出净画面」 |
| 反复试录同一段副歌 | 区间自动录制 | 分别定位到起止位置，点击入点和出点旁的「取当前」 |
| 高帧率 MV 或精确片段 | 离线导出 | 使用演出净画面，选整曲或设置入点、出点，支持 60 / 120 FPS |

### 实例 · 导出一段 4K 120 FPS 的 Live

成片示例 · [「理论武装」](https://www.bilibili.com/video/BV1d4UFzeEjk/) · [「海奏ララバイ」](https://www.bilibili.com/video/BV1NGUwzXEza/) · [离线导出完整指南](docs/离线导出.md)

1. 先选好人物和演唱版本，等歌曲准备完成。进入 **拍摄 → 游戏内录**，将录制方式切为 **离线导出**。
2. 选择 **4K（3840 × 2160）** 和 **120 FPS**。首次尝试可以把入点设为 30 秒、出点设为 40 秒，先导出 10 秒检查效果。
3. 声音来源选 **当前 Live 原声**，只保留所选版本的歌曲。若要收录游戏内其他声音，请改用实时录制和「游戏进程混音」。
4. 选择设备支持的编码器。初次可用 **画质优先 · 预设**。按需勾选歌词和黑边，追求细节时保持「降低渲染倍率提速」关闭。
5. 点击 **离线导出**。保持游戏运行，期间不要切歌、换人或拖动时间轴。完成后用 **打开目录** 查看文件。确认画面、歌词和声音无误后，点击 **整曲** 再正式导出。

### 码率和画质怎么选

| 模式 | 适用场景 | 参数怎么填 |
| --- | --- | --- |
| 画质优先 · 预设 | 第一次导出 | NVENC 下 H.264 预设为 CQ 18，HEVC 为 CQ 14。其他编码器以面板显示为准 |
| CBR · 恒定码率 | 希望码率相对稳定 | 选择推荐值或自填目标 Mbps |
| VBR · 可变码率 | 想控制平均体积，同时给复杂镜头更多码率 | 填写平均码率和更高的峰值 |
| CQ · 自定义画质 | 更在意发丝、粒子和快速运镜的细节 | 同一编码器下数值越小，通常画质越高，文件大小随画面变化 |

建议用同一段包含快速切镜和密集灯光的片段对比。先看本地原片，再看上传后的播放效果。视频平台可能重新编码，播放器显示的码率只代表当前播放流。

## 外部舞台（基础支持）

从 2.0.1 起，GakuStage 不再随包提供外置舞台资源。请自行准备有权使用的演出包。进入摄影模式后，Stage 会先确认原背景可恢复，再卸载摄影背景并载入外置舞台。卸载舞台后，在同一摄影会话内恢复原背景。

**旧包资源署名**　如果下载的包中包含《Meni Shuki♡Rush-sshu!》外置舞台资源，该资源仅供参考和学习使用。原作《赛马娘 Pretty Derby》由 Cygames 制作，动作与舞台按[原发布视频](https://www.youtube.com/watch?v=QDpnLL-ryEM)署名为 Cygames、anonRipper。相关权利归原权利人所有，请遵守原作者及权利人的使用条件。本说明不授予再分发许可。

2.0 的重点是游戏内置 Live。外部舞台目前提供基础入口，适合加载场景、自由取景和试播已有演出包。不同演出包能使用的轨道和效果取决于包内资源与当前版本的支持情况。

在 **舞台库 → 外部舞台** 导入演出包的 `stage.json`，按拍摄需要选择：

- **仅接入场景**　保留摄影角色和摄影相机，先看看布景、调整机位。
- **播放整套演出**　如果演出包提供了动作、镜头或音频，可以试播并检查效果。

制作演出包可参考[目录结构与清单示例](docs/外部演出包.md)。

## 已知问题

- 大量外部人物同台时，部分人物可能偏暗。遇到这种情况可先减少外部人物数量。
- 连续切换多首 Live 的稳定性仍待充分验证。长时间录制前建议先试录一小段。

## 后续计划

2.0.x 以兼容性和稳定性修正为主。2.1.0 计划继续完善播放与拍摄体验。外部舞台也会持续迭代，逐步改善场景加载、演出包兼容性和轨道控制。

旧版源码保留在 [1.0 分支](https://github.com/54yq/GakuStage/tree/1.0)。

## 致谢与许可

GakuStage 的项目代码采用 [GNU Affero General Public License v3.0](LICENSE)（AGPL-3.0-only），另有许可声明的部分除外。游戏本体及游戏资源不在本授权范围内。

感谢 [@crested-ezios](https://github.com/crested-ezios) 的 GakuLoader、GakuMotion、GakuAutoTools 和早期的 GakuBurstBridge，以及 GakuActors 的支持。项目使用 UnityPy、Vite 和 React。

第三方许可见 [GakuMotion](include/GakuMotion-LICENSE.txt)、[ScreenshotManager](include/ScreenshotManager/LICENSE)、[VideoExporter](include/VideoExporter/LICENSE) 和 [vgmstream](data/audio-decoder/vgmstream-COPYING.txt)。

组件来源、改编范围与许可全文位置见[第三方声明](THIRD_PARTY_NOTICES.md)。

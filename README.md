<p align="center"><img src="docs/icon.svg" width="84" height="84" alt="GakuStage 图标"></p>
<h1 align="center">GakuStage</h1>
<p align="center">《学园偶像大师》摄影模式的 3D Live 舞台插件 · Windows x64 · GakuLoader</p>
<p align="center">
  <a href="https://github.com/54yq/GakuStage/releases/tag/v2.2.0"><img alt="GakuStage v2.2.0" src="https://img.shields.io/badge/GakuStage-v2.2.0-5277d7"></a>
  <img alt="Windows x64" src="https://img.shields.io/badge/Windows-x64-2476b9">
  <img alt="Native Live" src="https://img.shields.io/badge/Live-Native-7662bd">
  <a href="https://www.bilibili.com/video/BV1d4UFzeEjk/"><img alt="4K 120 FPS" src="https://img.shields.io/badge/4K-120%20FPS-ce568c"></a>
</p>
<p align="center">
  <a href="https://github.com/54yq/GakuStage/releases/download/v2.2.0/GakuStage-v2.2.0-minimal.zip"><b>下载 2.2.0 精简包 · 263 MiB</b></a> ·
  <a href="docs/安装实例.md">安装与升级</a> · <a href="#第一次播放-live">快速上手</a> · <a href="#操作实例">操作实例</a> · <a href="docs/安装实例.md#常见问题">排错</a> · <a href="https://github.com/54yq/GakuStage/releases/tag/v2.2.0">更新说明</a>
</p>

在摄影模式中播放原生 Live，保留原曲的运镜、灯光和特效。你可以单独更换角色或演唱版本，也可以用自由视角拍照、实时录像，或导出带双语歌词的 MV。

<h3 align="center">4K 120 FPS 成片展示</h3>
<table align="center">
  <tr>
    <td align="center" width="50%"><a href="https://www.bilibili.com/video/BV1d4UFzeEjk/"><img src="https://i2.hdslb.com/bfs/archive/00612acd2bcaa6725781141ee9d6676f67df6e73.jpg" width="400" alt="CHINA「理论武装」"><br><b>▶ CHINA「理论武装」</b></a></td>
    <td align="center" width="50%"><a href="https://www.bilibili.com/video/BV1NGUwzXEza/"><img src="https://i1.hdslb.com/bfs/archive/8ed91512378842727c8b9cd79b96535262fb9df4.jpg" width="400" alt="秦谷美铃「海奏ララバイ」"><br><b>▶ 秦谷美铃「海奏ララバイ」</b></a></td>
  </tr>
</table>
<p align="center"><sub>点击封面前往哔哩哔哩。实际可选清晰度与帧率以播放器显示为准。</sub></p>

## 下载与安装

完全退出游戏。以 DMM 版 `gakumas.exe` 所在文件夹为游戏根目录。

| 下载 | 解压位置 | 检查 |
| --- | --- | --- |
| [GakuLoader Windows x64](https://github.com/Gaku-Mod-Tools/GakuLoader/releases/latest) | 游戏根目录 | 按 **F1** 可打开插件列表 |
| [GakuStage 2.2.0 精简包](https://github.com/54yq/GakuStage/releases/download/v2.2.0/GakuStage-v2.2.0-minimal.zip) | 根目录下的 `GakuLoader\plugins\` | `GakuStage.dll` 与 `GakuStage` 文件夹同级 |

首次载入请保持联网。内置 Live 无需另装 GakuMotion、Python 或 FFmpeg。

### 升级与资源修补

升级前备份插件、配置和个人资源。标准目录可直接合并覆盖，旧式独立目录请先看[升级步骤](docs/安装实例.md#从旧版升级)。缺少资源时，按[资源修补说明](docs/安装实例.md#资源修补)区分舞台依赖和摄影背景。

## 第一次播放 Live

1. 从 DMM 启动游戏，按 **F1** 打开 GakuStage。进入摄影模式，等到绿色「场景已连接」。
2. 在 **舞台库 → 内置舞台** 选择一首 Live，保留「自动匹配」，点击 **载入舞台**。
3. 等资源和音源就绪，在 **控制台** 点击 **播放**。结束后点击 **卸载舞台**，返回原摄影场景。

## 操作实例

| 想完成的操作 | 从哪里开始 | 实例 |
| --- | --- | --- |
| 让角色循环待机，单独切换配乐 | 内置舞台 → 考试舞台 | [在学园中庭换配乐](docs/操作实例.md#在学园中庭换配乐) |
| 播放完整结局曲，换人或换唱 | 内置舞台 → 结局舞台 | [换人并保留原唱](docs/操作实例.md#换人并保留原唱) |
| 调整外部人物的模型大小 | 控制台 → 人物表现微调 | [恢复模型原始大小](docs/操作实例.md#恢复模型原始大小) |
| 暂停并从侧面取景 | 控制台 → 启用自由视角 | [保存定格照](docs/操作实例.md#保存定格照) |
| 实时录制同一段副歌 | 拍摄 → 游戏内录 | [录制指定区间](docs/操作实例.md#录制指定区间) |
| 导出带歌词的 4K 120 FPS 视频 | 拍摄 → 游戏内录 | [试导出十秒视频](docs/离线导出.md#试导出十秒视频) |
| 导入自备演出包 | 舞台库 → 外部舞台 | [载入外部舞台](docs/操作实例.md#载入外部舞台) |

[考试场地与配乐对照](docs/考试舞台资源.md) · [画质与角色物理](docs/操作实例.md#画质与角色物理) · [编码与原声](docs/离线导出.md#编码设置) · [外部演出包格式](docs/外部演出包.md)

配合支持 Stage 拍摄接口的 [GakuMotion](https://github.com/crested-ezios/GakuMotion) 版本，可在 Motion 的拍摄页截图、录像或离线导出动作区间。两端共用一次拍摄会话，切换前请等上一次拍摄结束。

## 已知限制

- 考试舞台仅供摄影排演，部分场地的轮次对应关系仍待核实。
- 大量外部人物同台时，部分人物可能偏暗。连续切场的稳定性仍待验证，长时间录制前建议先试录。

## 致谢与许可

GakuStage 的项目代码采用 [GNU Affero General Public License v3.0](LICENSE)（AGPL-3.0-only），另有许可声明的部分除外。游戏本体及游戏资源不在本授权范围内。

感谢 [@crested-ezios](https://github.com/crested-ezios) 的 GakuLoader、GakuMotion、GakuAutoTools 和早期的 GakuBurstBridge，以及 GakuActors 的支持。项目使用 UnityPy、Vite 和 React。

第三方许可见 [GakuMotion](include/GakuMotion-LICENSE.txt)、[ScreenshotManager](include/ScreenshotManager/LICENSE)、[VideoExporter](include/VideoExporter/LICENSE) 和 [vgmstream](data/audio-decoder/vgmstream-COPYING.txt)。

组件来源、改编范围与许可全文位置见[第三方声明](THIRD_PARTY_NOTICES.md)。

[旧版源码](https://github.com/54yq/GakuStage/tree/1.0) · [旧包外置舞台署名](docs/操作实例.md#旧包资源署名)

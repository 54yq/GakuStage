<img src="docs/icon.svg" width="72" alt="GakuStage">

# GakuStage 2.0.0

GakuStage 是《学园偶像大师》PC 版的 Live 播放与拍摄插件。2.0 以游戏原生 Live 为基础，把选曲、换装、换唱和拍摄放在同一套工作流程里。

[下载 GakuStage 2.0.0 精简包](https://github.com/54yq/GakuStage/releases/download/v2.0.0/GakuStage-v2.0.0-minimal.zip) · [旧目录清理工具](https://github.com/54yq/GakuStage/releases/download/v2.0.0/GakuStage-CleanLegacy.exe)

## 安装与升级

Windows x64 用户请先安装 [GakuLoader](https://github.com/Gaku-Mod-Tools/GakuLoader/releases/latest)。请下载上面的精简包，GitHub 自动生成的 Source code 仅供开发使用。

1. 退出游戏。若已安装旧版，先备份插件和个人配置。
2. 将 ZIP 完整解压到游戏目录下的 `GakuLoader/plugins/`。确认 `GakuStage.dll` 和 `GakuStage/` 在同一层。
3. 启动游戏，进入摄影模式，打开 GakuStage。首次加载缺少的演出资源时请保持联网。

**从 1.5.0 或 1.5.1 升级**　直接合并目录并覆盖同名文件，保留个人配置和游戏资源缓存。无需运行清理工具，也无需另装 Python、FFmpeg 或原声解码器。

**更早的安装目录**　如果 plugins 下还留有 `GakuStage.Assets`、`GakuStage.UI` 或 `GakuStage.ExternalStage` 等独立旧目录，请先备份并使用上方清理工具处理旧版残留，再解压新版。

## 从选曲到出片

在 **舞台库** 选一首 Live，确认出演人物、服装和演唱版本。等资源准备完成后，先用原曲镜头播放。想自己构图时，可以暂停、拖动时间轴，再打开自由视角。外部人物功能可配合 [GakuActors](https://github.com/54yq/GakuActors) 使用。

在 **拍摄** 页按用途选择输出方式。

| 想要的画面 | 推荐操作 |
| --- | --- |
| 一张定格照 | 暂停在目标画面，调整机位后拍照 |
| 边操作边录像 | 选择手动启停，按需录制游戏窗口或演出净画面 |
| 固定片段 | 设置入点和出点，使用区间自动录制 |
| 整首 MV 或高帧率片段 | 选择离线导出和当前 Live 原声，设置 60 或 120 FPS |

离线导出可单独选择歌词和黑边。原文与译文可以分别调整。选择 4K 或 120 FPS 前，建议先导出几秒，检查画质、声音和文件大小。可用编码器取决于显卡与驱动。详见[离线导出指南](docs/离线导出.md)。

## 已知问题

- 大量外部人物同台时，部分人物可能偏暗。遇到这种情况可先减少外部人物数量。
- 连续切换多首 Live 的稳定性仍待充分验证。长时间录制前建议先试录一小段。

## 后续计划

2.0.x 以兼容性和稳定性修正为主。2.1.0 计划继续完善播放与拍摄体验。旧版源码保留在 [main 分支](https://github.com/54yq/GakuStage/tree/main)。

## 致谢与许可

感谢 [@crested-ezios](https://github.com/crested-ezios) 的 GakuLoader、GakuMotion、GakuAutoTools 和早期的 GakuBurstBridge，以及 GakuActors 的支持。项目使用 UnityPy、Vite 和 React。

第三方许可见 [GakuMotion](include/GakuMotion-LICENSE.txt)、[ScreenshotManager](include/ScreenshotManager/LICENSE)、[VideoExporter](include/VideoExporter/LICENSE) 和 [vgmstream](data/audio-decoder/vgmstream-COPYING.txt)。

<p align="center">
  <img src="docs/icon.svg" width="84" height="84" alt="GakuStage Icon" />
</p>

<h1 align="center">GakuStage</h1>

<p align="center">
  《学园偶像大师》（Gakumas）独立 3D Live 舞台宿主与控制面板插件（基于 GakuLoader）
</p>

<p align="center">
  <a href="https://github.com/54yq/GakuStage/releases"><img src="https://img.shields.io/badge/release-v1.0.12-3b82f6?style=flat-square" alt="Release v1.0.12" /></a>
  <img src="https://img.shields.io/badge/platform-Windows%20x64-64748b?style=flat-square" alt="Windows x64" />
  <img src="https://img.shields.io/badge/host-GakuLoader-8b5cf6?style=flat-square" alt="GakuLoader" />
</p>

---

## ✨ 这是什么

**GakuStage** 可以让你在游戏的摄影模式中，**热接入游戏内置的 3D Live 舞台或外部自定义舞台**，并提供一套完整的舞台控制台，用于微调角色演出、预设镜头、舞台灯光、机关特效与歌曲音源。

---

## 🎯 核心功能

- **舞台库（内部舞台 + 外部舞台）**
  - 支持分类筛选（全员 Live / 角色个人曲 / 通用与活动舞台）、关键词搜索、已就绪筛选、快速定位当前舞台及按需显示资产 ID。
  - 支持直接复用游戏本地 Octo 缓存中的原生 3D 舞台模型，避免重复占用磁盘空间。
  - 兼容外部独立舞台包（`.bundle` / `.unity3d`），内置 `Meni Shuki Rush` 外部舞台示例。
- **舞台控制台**
  - **主控台与时间轴**：支持播放/暂停、逐帧前后步进（上一帧 / 下一帧）、进度拖动、循环播放、双语歌词预览、镜头/Live 出画实时帧率监控，以及顶部拉手条一键收放。
  - **演出与站位**：支持多角色位绑定摄影角色、表情与口型来源切换、跟随原演出站位或自由微调坐标（X/Y/Z/转向），以及比例适配、瞳孔跟随、暂停定格、角色道具与出汗曲线微调。
  - **镜头与光学**：支持切换原 Live 预设镜头、原曲镜头高度校正、原 Live 景深、镜头倍率、上下黑边（Letterbox）与原背景碰撞隔离。
  - **灯光与舞台环境**：支持光影冲突处理、7 组灯光快捷开关，以及 8 条原生舞台轨道独立控制（灯光、设备与机关、舞台特效、环境与场景、Gobo 投影、实体屏幕、道具灯效、Titan 叠层）。
  - **音频与场景 BGM 管理**：支持切换演出音源版本、选人自动切音源、独立音量与静音；进入摄影自动屏蔽游戏场景背景音乐，退出摄影自动恢复（支持手动切换与跨插件接管）。
  - **高级 · 原生轨道检查器**：内置双栏轨道搜索与片段查看器，方便排查和定位原生时间轴轨道。

---

## 📦 安装与使用

### 1. 环境要求
- 已安装 **GakuLoader**（以及联动的 **GakuMotion** / **GakuActors** 插件环境）。

### 2. 安装 1.0 极简包
1. 前往 [Releases](https://github.com/54yq/GakuStage/releases) 下载 `GakuStage-v1.0.12-minimal.zip`。
2. 解压到游戏的 `GakuLoader/plugins/` 目录，目录结构如下：
   ```text
   GakuLoader/plugins/
   ├── GakuStage.dll              # 插件本体
   ├── GakuStage.UI/              # 前端控制面板
   ├── GakuStage.Assets/          # 舞台索引与独立演出资源缓存目录
   ├── GakuMotion.ExternalStage/  # 外部舞台示例包（Meni Shuki Rush）
   ├── GakuStage.AudioCache.json  # 按需音频解码配置
   └── GakuStage.Downloader.json  # 下载器配置
   ```
3. 启动游戏并进入摄影模式，打开 **GakuStage** 面板即可使用外部舞台示例或接入已就绪的内置舞台。

> **关于内置 Live 完整演出资源**：  
> 为避免基础安装包体积过大，1.0 极简包（约 10 MB）不含离线预编译的演出时间轴包、演出配置及封面图。  
> 请前往独立附属资源仓库 **[GakuStage-Assets Releases](https://github.com/54yq/GakuStage-Assets/releases)** 按需下载（每个包均默认包含对应封面图）：
> - `GakuStage-v1.0.12-assets-full.7z`（全量曲库包）
> - `GakuStage-v1.0.12-assets-all-live.7z`（全员 Live 舞台包）
> - `GakuStage-v1.0.12-assets-solo-unit.7z`（角色个人曲与小队曲舞台包）
>
> 下载后直接解压覆盖到 `GakuLoader/plugins/` 目录即可。

---

## ⚠️ 已知问题与后续修复计划

以下问题已记录在案，将在后续 1.x 版本中逐步修复与优化：

- **《我要说了哦。》Live 演出**：后半段演出尚未完全调教好，后续会继续细化补齐。
- **部分场景灯光异常**：个别舞台场景存在灯光表现与原 Live 偏差的问题，后续逐一排查修正。
- **性能优化**：部分复杂舞台在高帧率/多轨道求值下的性能开销仍偏高，后续会持续优化帧率表现。

---

## 🛠 开发者构建指南

本仓库包含完整的插件源码、前端源码及离线资产处理工具链：

### 1. 编译 C++ 插件（`GakuStage.dll`）
```powershell
.\build.ps1
```
编译产物默认输出到 `build/native/GakuStage.dll`。

### 2. 构建前端面板（`GakuStage.UI`）
```powershell
node tools/build-panel.mjs
```
构建产物默认输出到 `build/panel/GakuStage.UI/`。

### 3. 离线舞台提取与校验工具（`tools/`）
- `tools/prepare_selected_stage.py`：单曲舞台资源与依赖准备
- `tools/build_native_live_batch.py`：批量构建内置 Live 摄影演出包
- `tools/extract_stage_covers.py`：从游戏本地缓存提取舞台封面与曲目方图
- `tools/verify_native_live_batch.py`：批量验收已安装的舞台与演出数据

---

## 📚 技术文档

更多内部实现与验收记录见 `docs/` 目录：
- [舞台库与控制台设计说明](docs/舞台库与控制台.md)
- [缓存复用与精简发布计划](docs/缓存复用与精简发布计划.md)
- [原生舞台导入与验收](docs/原生舞台导入与验收.md)
- [摄影演出预设说明](docs/摄影演出预设.md)
- [1.x 后续能力规划方案](docs/GakuStage-1.x-后续能力规划方案.md)

---

## 🙏 致谢

本项目离不开以下关联项目、作者与开源工具的支持与启发：

- **GakuLoader 生态**（[@crested-ezios](https://github.com/crested-ezios)）：提供插件加载框架、WebView 控制面板宿主与运行时服务接口。
- **[GakuMotion](https://github.com/crested-ezios/GakuMotion)**：提供摄影角色/时钟联动桥接、外部舞台曲线采样参考及场景背景音乐屏蔽思路（相关许可说明见 [`include/GakuMotion-LICENSE.txt`](include/GakuMotion-LICENSE.txt)）。
- **[GakuActors](https://github.com/54yq/GakuActors)**：提供摄影多角色导入、骨骼与物理联动支持。
- **[GakuBurstBridge](https://github.com/crested-ezios/GakuBurstBridge)** & **[GakuAutoTools](https://github.com/crested-ezios/GakuAutoTools)**：提供底层桥接头文件与实机自动化验收支持。
- **UnityPy** & **Vite / React**：分别支撑离线舞台资产解析工具链与前端控制面板构建。

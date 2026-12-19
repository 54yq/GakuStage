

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

Python、压缩库、FFmpeg 和 vgmstream 按实际随包版本使用各工具目录中的独立许可。游戏资源不属于项目授权范围。

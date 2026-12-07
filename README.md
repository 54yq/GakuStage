<p align="center">
  <img src="docs/icon.svg" width="72" height="72" alt="GakuStage Icon" />
</p>

# GakuStage

GakuStage 是《学园偶像大师》的独立 GakuLoader 舞台插件。alpha.28 左侧提供「舞台库」和「舞台控制台」。库内选择内部或外部舞台，接入当前摄影后可用控制台控制该舞台。详见 [舞台库与控制台交接说明](docs/舞台库与控制台.md)。

## 摄影接入验证

构建面板时，运行 `node tools/build-panel.mjs`。默认使用同工作区的 GakuMotion 发布校验前端及其依赖，也可把对应的 Motion `frontend` 目录传给脚本。Stage 负责内外部场景挂载、卸载和外部包管理，兼容已有舞台包目录。Meni 的场景动画由 Stage 求值，通过 Motion 获取摄影角色、定位和时钟。

- 将 `build/native/GakuStage.dll` 和 `build/panel/GakuStage.UI` 放在 `GakuLoader/plugins` 下。将 `build/GakuStage.Assets` 内的样板文件合并到插件的同名目录。
- 进入摄影，在 Stage 面板接入外部 Meni 场景包。插件会从 `GakuStage.Assets` 或现有的 `GakuMotion.ExternalStage` 读取包。验证时先卸载 Motion 当前挂载的外部舞台，避免同一个场景同时归两个插件管理。
- 接入全员舞台 `env_3d_live_all001-00-noon`，检查舞台出现、摄影原背景隐藏和人物仍可见。卸载后检查原背景恢复，再重复接入。面板只有收到插件的挂载确认才显示“已接入”。

离线生成样板文件可运行以下命令。可选的同名 `.bundle.deps` 文件按加载顺序逐行列出与主包同目录的依赖文件。

```powershell
python tools/prepare_native_bundles.py --cache 'G:/Game/Normal/gakumas/octo/v1/400' env_3d_live_all001-00-noon
```

## 原生播放时间轴

已核对全员舞台的环境包和 `tln_live_all-001` 是两个独立的 Unity 场景包。后者含 15 个 PlayableDirector 和 302 个 AnimationClip，并有 20 个目录依赖，均在本机缓存。环境样板已准备好，时间轴尚未接入运行时。接下来需核对曲目与演出版本对应的时间轴、场景对象绑定和播放时钟，再从该时间轴接入舞台相关轨道。游戏的 Live 加载流程会单独装配环境、时间轴、演员、摄影机及音频。

## Meni 场景和舞台曲线验证

alpha.8 提供独立的 `stage.mountMeniGeometry` 面板桥接入口，供隔离验证。入口读取现有 `GakuMotion.ExternalStage/meni-shuki-rush-scene.bundle`，通过 Motion 的摄影、角色和源时间接口取得输入。Stage 自己加载场景，在接管摄影背景前绑定舞台根、两扇门及三组动态网格，再按原 VMD 关键帧和 30 fps 源时间更新相应物体及材质灯光帧。其他演出效果继续走原入口，待迁移完整后再切换默认入口。

本地验证通过舞台源帧采样，以及对现有 Unity 场景包的六个对象名称和流式场景类型核对。游戏安装和实机渲染尚未验证。舞台曲线与其采样数学来自 GakuMotion 的现有 Meni 实现，见 `include/GakuMotion-LICENSE.txt`。

## 内部舞台按需下载

alpha.11 在内部舞台列表上提供「下载舞台」。点击后按目录里的依赖顺序准备资源，优先使用已校验的本地库和游戏缓存，再请求缺少的资源。下载完成后按钮变为「接入当前摄影」。按需准备只处理所选场景和它的依赖。

本机安装时将 build/GakuStage.Downloader.json 放入 GakuLoader/plugins。它记录 Python、prepare_selected_stage.py 和进度文件的绝对路径。本机使用工作区中的现有资源清单和下载缓存。内置场景包与原生演出时间轴分开发行，场景下载完成只代表可以尝试加载场景。

## Roar 摄影时间轴样板

alpha.13 为 env_3d_live_jsna006-00-noon 追加 roar-stage-timeline.bundle。运行 tools/prepare_roar_timeline.py 可从已经解析的 jsna006-timeline-audit 工作目录构建摄影样板。样板保留 Light、EquipmentController、Effect、Environment、Gobo 的绑定，将这五个 Director 设为手动求值，停用其余 Director、包内 Camera、AudioSource 和摄影不需要的演员根。Stage 先装载环境，再装载时间轴场景。卸载先停图并释放时间轴场景，再卸载环境及恢复摄影背景。

页面播放、暂停和进度会调用同一个舞台时钟。实机验收按原背景、暂停于两个不同时间点的舞台图和卸载恢复图检查，另外核对状态中 nativeTimeline、time、duration、playing。其他内置舞台仍走各自的静态环境载入流程。

## 摄影演出预设

《Roar》样板包含两条可绑定到当前摄影角色的原生动作轨与 74 个原生镜头切点。控制台的「演出预设」沿用舞台播放时钟。具体的资产、相机交接和物理覆盖范围见 [演出预设交接说明](docs/摄影演出预设.md)。

原生舞台的资源盘点、摄影适配和实机对照共用一套清单。见 [原生舞台导入与验收](docs/原生舞台导入与验收.md)。

## 默认歌曲和换唱音源

默认版本按原生 `tln_live_*` 时间轴里 BGM 轨道的 AudioClip 引用读取。换唱配置使用相应的 `sud_music_live_*-<演唱者>_true-001` 原始资源包，并沿用同一条 BGM 轨的起点、裁剪和增益。舞台时间轴继续驱动烟花等演出效果。

插件先查游戏安装目录里的 Octo 缓存，再查 Stage 的原始资源缓存。音源配方启用按需获取时，缺失资源从游戏官方资源端下载并按目录校验。解码结果通过管道送回插件内存。换唱期间旧版本继续播放，替换版就绪时以当前舞台时间切换，暂停状态和表情设置一并交接。

`tools/verify_library_audio.py` 从现有安装的演出配置读取音源，只有采样参数和 PCM 都与旧 WAV 一致的版本才加入发布配方。完整曲库使用装有 UnityPy 的 Python 运行 `tools/build_compact_acceptance.py --full-library`，默认读取项目的音源配方。有演出配置缺少游戏音源路径，或有舞台对象仍引用歌曲包时，打包会报错。打包在副本中解除停用的 Audio Director 和预载表对歌曲的引用。发布包包含 `GakuStage.AudioRecipes.json`。用户本机的 `GakuStage.AudioCache.json` 提供 Python、解码 worker 和游戏资源目录数据库路径。

Actors 导入角色在摄影演出中的零时间步 Swing 修复、交还验收及复盘，见 [0.2.28 修复复盘](<docs/Actors 导入角色零时间步 Swing 修复复盘.md>)。

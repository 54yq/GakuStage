# Stage 全量资源构建

在 GakuStage 项目根目录使用 Python 3.10+ 标准库。资源清单决定收录范围，源目录指向 plugins。保留发行清单及旧压缩包作恢复来源。不要将整个游戏插件目录打包。

```powershell
$tool = 'tools/stage_asset_store.py'
$store = 'build/stage-assets'
$manifest = 'build/release-1.4.0/assets-manifest.json'
python $tool $store build $manifest 'G:/Game/Normal/gakumas/GakuLoader/plugins'
# 每次采用 build 输出的清单路径。以下是已验证的 1.4.0 资源快照。
$catalog = "$store/catalogs/9cd619eddf6ffddd9babf1fdf355fec54e1b78ff26c417c01bafdc5347d7eaa1.json"
python $tool $store verify $catalog
python $tool $store export $catalog build/full-export
python -B tools/test_stage_asset_store.py
```

- objects 按 SHA-256 保存文件或换唱差异。catalogs 保存各版路径、目标哈希、默认配置引用和差异哈希。两个目录一起保留。修改换唱编码时须保留旧解码逻辑。
- 更新资源时从审核后的新版 files 清单构建，字段沿用 bytes 和 sha256。使用新版清单路径执行 export，附加 --previous 旧版资源清单路径即可生成覆盖目录。覆盖包仅适用于完整安装了指定旧版的用户。若有删除项，重新导出干净目录并单独规划迁移。
- 导出目标必须不存在。失败的 .partial- 目录不能用于发布。全量导出后沿用原压缩分卷流程，归档根目录为 GakuStage。发布前核对归档解压结果。工具不上传、不安装、不自动调用旧打包脚本。
- 插件、界面或外置舞台逻辑变更时先核对是否改动清单内资源。资源不变时沿用全量包并走轻量更新。用户导入的外置舞台不加入发行清单。
- 本次 1.4.0 共 1699 个文件，4650628424 字节。242 个换唱配置复用默认内容。资源库含清单共 3568154499 字节。回读导出目录重新构建得到同一清单，新增对象 0 字节。此统计不含文件系统分配开销，不能推算 7z 体积或运行时内存。

## 可选的缓存版

在项目根目录使用上文的 $catalog 和 $store。仅使用可信的本地构建包。缓存版需要 Python 和 tools 下的 stage_cache_package.py、stage_asset_store.py。它不能直接解压安装。

```powershell
$cache = 'G:/Game/Normal/gakumas/octo/v1/400'
$pkg = 'build/stage-assets/1.4.0.stagecache'
$script = 'tools/stage_cache_package.py'
# 仅构建时执行下一行，已有成品可跳过。输出必须是新路径。
python -B $script pack $pkg $cache $store $catalog ../../../Gakumas-Resource-Downloader/data/catalog.sqlite3
python -B $script verify $pkg $cache
# 校验成功后可还原到新目录，需要约 4.66 GB 空间。
python -B $script restore $pkg $cache build/restored-stage
```

缓存只读。57 个文件直接使用缓存字节，236 个用包内保存的前 256 字节恢复文件头。还原时先检查缓存原始哈希，再验证每个文件的目标长度和 SHA-256。缓存缺失或变更时使用独立全量包。失败时不得安装 partial 目录。还原后仍使用原有安装布局，不改变运行时的加载行为。

本机 1.4.0.stagecache 共 1696694920 字节，SHA-256 为 f50198a0beae01b41bf6b554564b6a48e92979b76fde4d37419886aed13272c1。完整回读验证通过 1699 项。不同游戏版本和缓存状态需重新验证。

## 运行时缓存挂载模式

使用同一份 stagecache，另需 tools/stage_runtime_indexes.py 和构建机上的只读 Octo 目录数据库。先设置上一节的变量。仅用于新目录，覆盖旧目录不会移除旧文件。

```powershell
$db = '../../../Gakumas-Resource-Downloader/data/catalog.sqlite3'
python -B $script restore $pkg $cache build/runtime-stage --runtime-db $db
```

生成时核对每个依赖所属的 .deps、游戏缓存 SHA-256、Stage 实际加载方法、恢复内容及下载索引。无法按运行时方法还原的文件继续落盘。保留本地时间轴和配置。可复用资源由 Stage 读取 .bundle.octo.tsv 后从 Octo 挂载。精简目录依赖游戏缓存，缓存失效且无法修复时用普通 restore 导出完整目录。

本机验证 155 份依赖清单没有未覆盖项，省略 293 个资源文件，安装树 3176870919 字节。已安装的 1.5.11 仅更新 69 份索引，所有已有资源都保留。原 1.4.0 清单仍描述原始发行文件，重建该快照应从原库存导出，不可直接把更新后的安装目录作为旧版输入。恢复记录位于历史工作归档/01_安装与配置备份/Stage-cache-index-20261212-194716/restore.json，before_after 第一项为空表示此前不存在。

## 原生时间轴差异包

此模式影响资源交付。还原出的演出时间轴仍是 Stage 准备过的文件，保留手动时钟、轨道筛选、相机绑定和播放器配置。只对已验证的本机 1.4.0 资源快照生成差异，不改变游戏缓存。H.I.F. 两份演出包共用 tln_hif_final-001_battle，ROAR 共用 tln_live_jsna-006。

### 使用

在项目根目录运行。仅使用可信的本地构建产物，先比对成品 SHA-256。check 仅检查本地缓存是否匹配，使用标准库即可。实际还原和构建还需 Python lz4 4.4.5 和 Zstandard 共享库。默认使用 Git for Windows 安装目录下的 libzstd.dll，可通过 STAGE_ZSTD 指定受信任 DLL 的绝对路径。生成差异时还使用工作区中已有的 Gakumas-Resource-Downloader 工具。

```powershell
$python = '../../../Gakumas-Resource-Downloader/.venv/Scripts/python.exe'
$cache = 'G:/Game/Normal/gakumas/octo/v1/400'
$db = '../../../Gakumas-Resource-Downloader/data/catalog.sqlite3'
$inputPackage = 'build/stage-assets/1.4.0.stagecache'
$delta = 'build/stage-assets/1.4.0-native.stagecache'
$script = 'tools/stage_cache_package.py'
Get-FileHash $delta -Algorithm SHA256
python -B $script check $delta $cache
# 导出到新目录。去掉 --runtime-db $db 则完整还原 1.4.0 原始文件。
& $python -B $script restore $delta $cache build/timeline-runtime-stage --runtime-db $db
# 以下仅供维护者用原缓存包重新构建
& $python -B tools/stage_timeline_delta.py $inputPackage $cache $db build/stage-assets/rebuilt.stagecache
& $python -B -m unittest discover -s tools -p 'test_stage_*.py'
```

### 校验和回退

- 本机差异包 174897016 字节，SHA-256 为 26e5ac01480a0967d4f4139bf6db527df6962bc98d0b0aa07234108ad76e2f71。
- 293 份普通缓存和 67 份原生时间轴缓存均须匹配。游戏更新或清理缓存后应先重跑 check。若只缺时间轴，可使用 1.4.0.stagecache。普通缓存也不匹配则使用独立全量包。
- 80 个文件原本合计 1706395316 字节。对 UnityFS 内容解压，使用原生内容作为 Zstandard 前缀生成差异，保留目标块表和文件头。差异数据合计 26413784 字节。恢复时按原块边界编码，校验目标 SHA-256。编码库输出变化也会触发保护。
- 还原会用 CPU 重建时间轴，耗时随机器变化。请保留足够导出空间，完整还原至少需要 4.66 GB。差异包大小不代表安装占用，游戏运行时无需加载 Zstandard。

### 本地验证记录

第一轮 1.4.0-timeline.stagecache 包含 78 份差异及 2 份完整 H.I.F. 文件。完整模式落盘回读核验 1699 个文件，运行时挂载模式落盘回读核验 1410 个文件，共 3176870919 字节。第二轮 1.4.0-native.stagecache 将 H.I.F. 也改为差异存储。逐项核对两版的共同数据、78 项原有差异引用和两份 H.I.F. 还原内容，确认输出一致。最终版 check 通过全部 360 份缓存。发行前仍需在目标环境验收。

## 1.5.12 按需准备包

本机构建文件为 build/stage-prepare/GakuStage-v1.5.12-on-demand.zip，基于 1.4.0 资源快照。归档有 1358 个文件，172772351 字节，解压 427577130 字节。SHA-256 为 3186896a9dc8a3507bf74aea705c99ae12170d638952aa8d87fb947233382195。

### 使用和兼容性

- Windows x64 本地测试包。新安装时将 ZIP 的 GakuStage.dll 和 GakuStage 目录放到 GakuLoader/plugins。已安装完整版时保留原 Assets 和外置舞台。不要删除原资源。按需安装不自动回收旧文件。
- 通过 Stage 面板选择内置舞台时先请求 stage.cache.prepare。只有索引命中且时间轴不存在时才检查对应原生缓存。命中后由独立进程还原。缺失时调用已有缓存下载和游戏导入流程。只在完成后切换舞台。再次选中直接使用已存在文件。已有同名文件优先，工具不会自动替换手工修改的时间轴。已有文件被损坏时须先备份移出，再重新选择。
- Prepare 目录包括专用解释器、依赖、脚本、requests.tsv、timelines.zip，请整体保留。舞台生成文件仍在 Assets。运行时不依赖开发目录或额外安装的 Python、Git、SQLite。制作包时仍需本地数据库、缓存及指定工具环境。仅用于本地验证，未上传。
- 242 个换唱配置在安装包中以 .vocal.json 保存，仅允许合并 audio、performanceVersion、vocalResource、vocalFaceChoices。已有完整换唱配置优先。默认演出参数来自同目录的 .performance.json。外置舞台保持独立。
- 插件接口直接调用方须先调用 stage.cache_prepare，轮询 stage.cache_status 至 working 为 false 且无 error、failed，再执行 stage.mount_native。界面已串联这几步。普通检查缓存入口仍检查已安装舞台依赖。
- 80 份时间轴差异中，按现有默认和换唱配置、备用命名共建立 310 条请求映射，指向 67 个不同目标。其余 13 份历史或备用差异保留在包内。试听、音频及其他挂载依赖仍走原流程。首用时磁盘占用会增长。
- 初次测试覆盖了 67 个目标逐一首次还原、再次进入、SHA-256 对比，以及缺失源文件时拒绝写入。测试未触发真实联网下载。最终包中 242 份换唱配置用 C++ 读取并逐字段比对原配置。实际游戏仍需重新加载 DLL 才能运行此版本。

### 构建与验证

在项目根目录使用 G 盘临时目录。以下各输出目录选用未存在路径。测试程序 tools/test_stage_prepare.cpp 使用 build.ps1 相同的 MSVC 头文件和库，作为控制台程序编译，去掉 /LD。

```powershell
$env:TEMP = $env:TMP = (Resolve-Path build/ext-motion/tmp).Path
$python = '../../../Gakumas-Resource-Downloader/.venv/Scripts/python.exe'
$cache = 'G:/Game/Normal/gakumas/octo/v1/400'
$db = '../../../Gakumas-Resource-Downloader/data/catalog.sqlite3'
$stage = 'build/stage-prepare'
$root = "$stage/game/GakuLoader/plugins"
& $python -B tools/build_stage_prepare.py build/stage-assets/1.4.0-native.stagecache $cache $db $root
./build.ps1 -OutputRoot "$stage/compact"
node tools/build-panel.mjs "$stage/panel" --skip-covers
python -B tools/package_stage_on_demand.py $root "$stage/panel" "$stage/compact/native/GakuStage.dll" "$stage/GakuStage-v1.5.12-on-demand.zip"
python -B tools/test_stage_preparation_integration.py "$stage/check.exe" "$root/GakuStage/Prepare" $cache
```

用 check.exe --profiles 解压后的Assets目录 原始Assets目录 逐项核对换唱配置。集成测试只使用临时目录内的游戏布局。本机安装前备份和哈希清单位于历史工作归档/01_安装与配置备份/Stage-prepare-1.5.12-20261212-202303。恢复时退出游戏，按 install.json 和 ui.json 检查是否仍是本版，保留后续更新，使用备份的 GakuStage.dll 和 index.html 恢复对应入口。loaded.dll 是本次安装时仍由游戏占用的旧 DLL，保留到进程退出。

## 1.5.15 按需更新

面板的“检查更新”仍只比较 GitHub 最新发布和运行中的插件版本。安装配套更新后，选内置舞台时先调用 stage.cache.prepare，再调用 stage.mountNative。自动化直接挂载前也需要调用 prepare 并等到 stage.cache.status 完成。外置舞台不参与。

- 插件版本来自 pluginVersion。Prepare/versions.tsv 的首行记录 timelines.zip 的 SHA-256 和长度，后续每行记录目标文件名、输出 SHA-256、字节数和已知历史哈希。准备状态中的 packageVersion 和 timelineVersion 分别是清单声明的差异包和本曲目标哈希。运行时仅核对包长度，生成时校验目标元数据、补丁和输出，避免反复读取整个 ZIP。
- 首次遇到未登记的本地时间轴时只校验所选文件。已经匹配就补登记，已知旧版才准备原生依赖并在同目录校验临时文件后原子替换。陌生内容保留并报错。新版本的历史哈希来自 data/timeline-history.json。
- Prepare/Generated/*.stamp 记录目标哈希、大小和最后写入时间。重复选择同一输出时只查小索引、登记文件和文件属性。相同长度且时间戳未变的外部修改不会触发重验，需要重新验证时可移走对应 stamp。旧包无 versions.tsv 时仍按旧机制运行。
- tools/build_stage_prepare.py 和 tools/package_stage_effects.py 在写完差异包后生成版本清单。发行前先核对输出，再运行 python -B tools/stage_timeline_versions.py <Prepare目录> --record-release 并纳入版本库，确保后续版本能识别本次输出。更新分发要同时包含匹配的生成器、索引、差异包和插件，不分发 Generated。未来如有曲目映射变更也须同步 requests.tsv。
- tools/test_stage_updates.py 的参数依次为编译后的 test_stage_prepare.exe、Prepare 目录、包含旧对象的 stage-assets 路径和原生缓存目录。测试使用隔离临时目录。当前 310 个入口映射到 67 个输出，版本清单另保留 13 个备用输出。

## 1.5.17 单曲依赖修复

选择内置舞台和“补齐并重试”都从当前演出重新挂载。场景、演出各自从对应 .bundle.octo.tsv 中选出本次需要且未加载的依赖。仅将缺件交给修复队列，同一缓存路径合并，补齐后保留已验证结果并复查缺件。自动查找只访问预定缓存位置、扁平文件和适用的本地备用位置，不递归搜索整个游戏缓存。非标准目录中的副本可能需要重新下载。

stage.cache.status 的 scope 值为 timeline（时间轴）、mount（本次缺件）或 library（全库）。面板仅“全量检查”调用 stage.cache.repair。显式调用 stage.cache.check 或 stage.cache.repair 仍代表全库操作。全量检查覆盖已安装内置舞台清单中的游戏缓存，不负责更新插件或替换用户外置包。

tools/test_stage_scoped_repair.cpp 接受一个空测试目录和可选的本机 Assets 目录。隔离环境使用空下载索引验证缺件范围，不发起网络下载。传入 Assets 时还会只读校验《冠菊》两份清单并在测试目录演练缺件复验。

## 1.5.19 启动清理提示

覆盖解压标准包到 GakuLoader/plugins 后，插件激活时由 Prepare/stage_legacy_cleanup.py 后台核对 1.4.0 官方清单。估算使用文件逻辑大小，实际可用空间变化可能受文件系统压缩和分配单元影响。命中后默认选“否”，下次启动再提示。确认“是”会永久删除复验通过的旧文件，不移入回收站。后续按需还原时间轴，可能需要联网补齐缺件。

data/legacy-1.4.0.json 仅列出原版 293 个依赖、242 个换唱配置、80 份时间轴及 2 个旧界面文件。跳过已登记的生成物、被修改的文件、链接和当前界面引用。无匹配或清理完成后在 Prepare/Generated/legacy-1.4.0.done 记录结果，禁止将 Generated 打入分发包。旧时间轴与新版字节一致但没有登记文件时无法区分来源，也会计入提示。

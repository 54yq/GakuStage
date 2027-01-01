"""Download the selected stable release and queue a plugins-only Loader update.

Run with Prepare/python.exe -I -B. The application never passes a URL, archive,
destination, or file list. The embedded Python distribution has no _ssl module.
"""
import ctypes as ct
from ctypes import wintypes as wt
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import sys
import time
from urllib.parse import urlsplit
import uuid
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED, BadZipFile

REPO = "54yq/GakuStage"
LATEST = "https://api.github.com/repos/" + REPO + "/releases/latest"
MAX_DOWNLOAD = 768 * 1024**2
MAX_EXPANDED = 1536 * 1024**2
BLOCK = 256 * 1024
SHA = re.compile("[a-f0-9]{64}")
VERSION = re.compile(r"(?:0|[1-9]\d{0,5})(?:\.(?:0|[1-9]\d{0,5})){2}", re.ASCII)


class UpdateError(Exception):
    pass


def demand(value, reason):
    if not value:
        raise UpdateError(reason)


def version(value):
    demand(isinstance(value, str) and VERSION.fullmatch(value), "版本号无效。")
    return tuple(map(int, value.split(".")))


def allowed_url(url, api):
    parts = urlsplit(url)
    hosts = {"api.github.com"} if api else {
        "github.com", "release-assets.githubusercontent.com", "objects.githubusercontent.com"}
    demand(parts.scheme == "https" and parts.netloc in hosts and not parts.fragment and
           not re.search(r"[\x00-\x20\\]", url), "下载跳转地址异常。")
    return parts


def chunks(url, limit):
    # WinHTTP uses system proxy settings and the normal Windows TLS checks.
    # Redirects are checked before following, including HTTPS to HTTP changes.
    dll = ct.WinDLL("winhttp", use_last_error=True)
    H, D, W, P = wt.HANDLE, wt.DWORD, wt.LPCWSTR, ct.c_void_p

    def api(name, result, *args):
        fn = getattr(dll, "WinHttp" + name)
        fn.argtypes, fn.restype = args, result
        return fn

    session = api("Open", H, W, D, W, W, D)
    connect = api("Connect", H, H, W, wt.WORD, D)
    request = api("OpenRequest", H, H, W, W, W, W, P, D)
    timeouts = api("SetTimeouts", wt.BOOL, H, ct.c_int, ct.c_int, ct.c_int, ct.c_int)
    option = api("SetOption", wt.BOOL, H, D, P, D)
    send = api("SendRequest", wt.BOOL, H, W, D, P, D, D, ct.c_size_t)
    receive = api("ReceiveResponse", wt.BOOL, H, P)
    query = api("QueryHeaders", wt.BOOL, H, D, W, P, P, P)
    read = api("ReadData", wt.BOOL, H, P, D, P)
    close = api("CloseHandle", wt.BOOL, H)

    def check(result):
        if not result:
            raise UpdateError(f"连接 GitHub 失败（Windows {ct.get_last_error()}），请重试或手动下载。")
        return result

    start = time.monotonic()
    is_api = url == LATEST
    ctx = check(session("GakuStage-Updater", 4, None, None, 0))
    try:
        check(timeouts(ctx, 10000, 12000, 15000, 30000))
        for _ in range(5):
            parsed = allowed_url(url, is_api)
            path = parsed.path + ("?" + parsed.query if parsed.query else "")
            server = check(connect(ctx, parsed.hostname, 443, 0))
            req = None
            try:
                req = check(request(server, "GET", path, None, None, None, 0x00800000))
                # WINHTTP_OPTION_DISABLE_FEATURE, WINHTTP_DISABLE_REDIRECTS.
                check(option(req, 63, ct.byref(D(2)), 4))
                headers = "Cache-Control: no-cache\r\n"
                check(send(req, headers, len(headers), None, 0, 0, 0))
                check(receive(req, None))
                code = D()
                check(query(req, 19 | 0x20000000, None, ct.byref(code), ct.byref(D(4)), None))
                if code.value in (301, 302, 303, 307, 308):
                    location = ct.create_unicode_buffer(8192)
                    check(query(req, 33, None, location, ct.byref(D(ct.sizeof(location))), None))
                    url = location.value
                    continue
                demand(code.value == 200, f"GitHub 返回 HTTP {code.value}，请稍后重试。")
                buf, got, total = ct.create_string_buffer(BLOCK), D(), 0
                while True:
                    check(read(req, buf, BLOCK, ct.byref(got)))
                    if not got.value:
                        return
                    total += got.value
                    demand(total <= limit, "下载内容超过预期大小。")
                    demand(time.monotonic() - start < 1800, "下载超时，请重试。")
                    yield buf[:got.value]
            finally:
                if req:
                    close(req)
                close(server)
        raise UpdateError("GitHub 重定向次数过多。")
    finally:
        close(ctx)


def select_release(doc, current, tag, expected):
    demand(tag.startswith("v") and version(tag[1:]) > version(current), "只允许升级到更高的正式版。")
    demand(doc.get("tag_name") == tag and doc.get("prerelease") is False and doc.get("draft") is False
           and doc.get("html_url") == f"https://github.com/{REPO}/releases/tag/{tag}",
           "最新发布已变化，请重新检查更新。")
    name = f"GakuStage-{tag}-minimal.zip"
    matches = [a for a in doc["assets"] if a.get("name") == name]
    demand(len(matches) == 1, "未找到唯一匹配的精简包，请手动安装。")
    asset = matches[0]
    url = f"https://github.com/{REPO}/releases/download/{tag}/{name}"
    demand(asset.get("state") == "uploaded" and asset.get("browser_download_url") == url and
           SHA.fullmatch(expected) and asset.get("digest") == "sha256:" + expected and
           type(asset.get("size")) is int and 0 < asset["size"] <= MAX_DOWNLOAD,
           "精简包信息已变化或缺少校验值，请重新检查更新。")
    return url, asset["size"]


def download(file, url, size, sha, report):
    done, prev, digest = 0, 0, hashlib.sha256()
    with file.open("xb") as output:
        for data in chunks(url, size):
            output.write(data)
            digest.update(data)
            done += len(data)
            if time.monotonic() >= prev + .25:
                report("downloading", "正在下载精简包", done, size)
                prev = time.monotonic()
    demand(done == size and digest.hexdigest() == sha, "文件不完整或 SHA-256 不匹配，已停止更新。")


def plain(path, directory):
    attrs = path.lstat()
    return not (attrs.st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT) and (
        stat.S_ISDIR(attrs.st_mode) if directory else stat.S_ISREG(attrs.st_mode) and attrs.st_nlink == 1)


def safe_tree(root, rel):
    # Reject redirections in both payload and existing destination trees.
    p = root
    parts = Path(rel).parts
    for i, part in enumerate(parts):
        p = p / part
        if os.path.lexists(p):
            demand(plain(p, i < len(parts) - 1), "安装目录含链接或文件冲突，请手动安装。")
    return p


def safe_name(item):
    name = item.orig_filename
    parts = name.split("/")
    demand(name == item.filename and len(name) < 201 and
           (name in {"GakuStage.dll", "GakuStage/安装实例.md", "GakuStage/NativeAudio.json",
                     "GakuStage/StageOctoObjects.tsv", "GakuStage/AudioRecipes.json",
                     "GakuStage/Assets/gkamsZHFontMIX.otf", "GakuStage/Assets/StageResources.gsr"} or
            name.startswith(("GakuStage/UI/", "GakuStage/licenses/", "GakuStage/Prepare/",
                             "GakuStage/Tools/FFmpeg/", "GakuStage/Tools/AudioDecoder/"))) and
           not name.casefold().startswith(("gakustage/ui/covers/", "gakustage/prepare/generated/")) and
           item.compress_type in (ZIP_DEFLATED, ZIP_STORED) and not item.flag_bits & 1 and
           stat.S_IFMT(item.external_attr >> 16) in (0, stat.S_IFREG) and
           not (item.external_attr & 0x400), "精简包中含不支持的路径或文件类型。")
    for part in parts:
        demand(re.fullmatch(r"[\w.+-]+", part, re.ASCII) or part == "安装实例.md", "文件名不安全。")
        demand(not part.endswith(".") and not re.fullmatch(
            r"(?i)(?:con|prn|aux|nul|com[0-9]|lpt[0-9])(?:\..*)?", part), "文件名与系统设备冲突。")
    return name


def unpack(file, payload, plugins, target, report):
    with ZipFile(file) as archive:
        items = archive.infolist()
        demand(0 < len(items) <= 2048, "精简包文件数异常。")
        total = sum(i.file_size for i in items)
        demand(0 < total <= MAX_EXPANDED, "解压大小异常。")
        demand(shutil.disk_usage(payload).free > 3 * total + 64 * 1024**2, "磁盘空间不足，请预留解压与回滚空间。")
        names = [safe_name(i) for i in items]
        demand(len(set(n.lower() for n in names)) == len(names), "精简包中存在重名文件。")
        required = {"GakuStage.dll", "GakuStage/UI/index.html", "GakuStage/UI/version.txt",
                    "GakuStage/UI/native_live_stages.json", "GakuStage/Assets/StageResources.gsr",
                    "GakuStage/Prepare/python.exe", "GakuStage/Prepare/stage_prepare_worker.py"}
        demand(required.issubset(names) and archive.getinfo("GakuStage/UI/version.txt").file_size < 32
               and archive.read("GakuStage/UI/version.txt").decode("utf-8").strip() == target,
               "精简包缺少必要文件或内部版本号不匹配。")
        files = []
        for i, (item, name) in enumerate(zip(items, names)):
            safe_tree(plugins, name)
            path = safe_tree(payload, name)
            path.parent.mkdir(parents=True, exist_ok=True)
            digest, size = hashlib.sha256(), 0
            with archive.open(item) as src, path.open("xb") as dst:
                for block in iter(lambda: src.read(BLOCK), b""):
                    size += len(block)
                    demand(size <= item.file_size, "解压大小与目录不一致。")
                    digest.update(block)
                    dst.write(block)
            demand(size == item.file_size, "解压文件长度不符。")
            files.append(dict(targetRoot="plugins", relativeTargetPath=name, sha256=digest.hexdigest()))
            if i % 8 == 0:
                report("extracting", "正在校验并准备文件", i + 1, len(items))
        return files


def check_loader(root):
    binary = root.parent / "version.dll"
    demand(root.name.casefold() == "gakuloader" and (root / "tools/GakuUpdater.exe").is_file()
           and binary.is_file(), "需要支持重启更新的 GakuLoader，请先手动升级 Loader。")
    dll = ct.WinDLL("version")
    n = dll.GetFileVersionInfoSizeW(str(binary), None)
    demand(0 < n < 1024**2, "无法确认 Loader 版本，请手动安装。")
    buffer = ct.create_string_buffer(n)
    info, length = ct.POINTER(wt.DWORD)(), wt.UINT()
    demand(dll.GetFileVersionInfoW(str(binary), 0, n, buffer) and
           dll.VerQueryValueW(buffer, "\\", ct.byref(info), ct.byref(length)) and
           length.value >= 16 and info[0] == 0xFEEF04BD and
           (info[2] >> 16, info[2] & 65535, info[3] >> 16) >= (1, 2, 2),
           "自动安装需要 GakuLoader 1.2.2 或更新版本。")


def publish(root, file, target, report):
    staging = root / "Staging"
    tx = "gakustage-" + uuid.uuid4().hex
    payload = safe_tree(root, "Staging/payloads/" + tx)
    payload.mkdir(parents=True)
    pending = staging / "pending-updates.json"
    temp = staging / (tx + ".json")
    committed = False
    try:
        files = unpack(file, payload, root / "plugins", target, report)
        operation = dict(txId=tx, packageId="gakustage", kind="plugin", action="update",
                         targetVersion=target, payloadDir=tx, requiresCoreUpdater=False, files=files)
        with temp.open("x", encoding="utf-8") as out:
            json.dump(dict(schema="gakuloader-staging/1", operations=[operation]), out)
            out.flush()
            os.fsync(out.fileno())
        # Windows rename is atomic and refuses an existing destination. Never
        # overwrite another plugin's queue, even if it appeared during download.
        try:
            os.rename(temp, pending)
        except FileExistsError:
            raise UpdateError("Loader 已有待处理更新，请重启游戏后重试。")
        committed = True
    finally:
        if not committed:
            temp.unlink(missing_ok=True)
            shutil.rmtree(payload)


def run(root, current, tag, expected, report):
    check_loader(root)
    demand(plain(root, True) and plain(root / "plugins", True), "安装目录含链接，请手动安装。")
    for legacy in ("GakuStage.Assets", "GakuStage.UI", "GakuStage.ExternalStage"):
        demand(not os.path.lexists(root / "plugins" / legacy), "检测到旧目录布局，请按升级说明手动安装。")
    path = safe_tree(root, "plugins/GakuStage/UI/version.txt")
    demand(path.read_text("utf-8").strip() == current, "磁盘版本已变化，请重启游戏。")
    pending = safe_tree(root, "Staging/pending-updates.json")
    demand(not pending.exists(), "Loader 已有待处理更新，请先重启游戏。")
    demand(tag.startswith("v") and version(tag[1:]) > version(current), "只允许升级到更高的正式版。")
    report("checking", "正在向 GitHub 核对版本和附件")
    doc = json.loads(b"".join(chunks(LATEST, 2 * 1024**2)))
    url, size = select_release(doc, current, tag, expected)
    pending.parent.mkdir(exist_ok=True)
    demand(shutil.disk_usage(root).free > size + 64 * 1024**2, "下载空间不足。")
    file = pending.parent / ("gakustage-" + uuid.uuid4().hex + ".part")
    try:
        download(file, url, size, expected, report)
        demand(path.read_text("utf-8").strip() == current, "下载期间本机版本已变化，请重启游戏。")
        report("extracting", "正在检查压缩包和安装目录")
        publish(root, file, tag[1:], report)
    finally:
        # The transaction may already be visible to Loader. A temporary lock
        # on the downloaded ZIP must not report a failed installation.
        try:
            file.unlink(missing_ok=True)
        except PermissionError:
            pass


def main(current, tag, expected, token):
    root = Path(__file__).absolute().parents[3]
    demand(re.fullmatch("[0-9-]{1,50}", token), "任务标识无效。")
    result = safe_tree(root, "Temp/gakustage-update-" + token + ".json")
    result.parent.mkdir(exist_ok=True)
    temp = result.with_suffix(".tmp")

    def report(phase, message, done=0, total=0):
        with temp.open("x", encoding="utf-8") as out:
            json.dump(dict(phase=phase, tag=tag, message=message, done=done, total=total), out, ensure_ascii=False)
        # A simultaneous progress poll can hold a short Windows read lock.
        # Retry without interrupting the transfer or discarding a prepared queue.
        for attempt in range(8):
            try:
                os.replace(temp, result)
                break
            except PermissionError:
                if attempt == 7:
                    temp.unlink(missing_ok=True)
                    if phase in ("ready", "failed"):
                        raise
                    return
                time.sleep(.03)

    try:
        run(root, current, tag, expected, report)
    except UpdateError as e:
        report("failed", str(e))
        return 1
    except (OSError, BadZipFile, ValueError, KeyError, TypeError, AttributeError, RuntimeError) as e:
        report("failed", f"更新准备失败（{type(e).__name__}），请检查网络、磁盘和写入权限，或手动安装。")
        return 1
    report("ready", "已校验并准备好更新。下次启动游戏时自动安装。")
    return 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))

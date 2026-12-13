"""Release verified Stage artifacts. Never enumerate game cache or external packages."""
import ctypes as c
from ctypes import wintypes as w
import hashlib
import json
import msvcrt
import os
from pathlib import Path
import stat
import sys
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parent
LEDGER = "e177c11787024093ea82789893179f5c126e03a4988d819c190a754bce932a90"
DONE = "release-v2.done"
k = c.WinDLL("kernel32", use_last_error=True)
k.CreateFileW.restype = w.HANDLE
k.CreateFileW.argtypes = [w.LPCWSTR,w.DWORD,w.DWORD,w.LPVOID,w.DWORD,w.DWORD,w.HANDLE]
k.OpenProcess.restype = w.HANDLE
k.CreateMutexW.restype = w.HANDLE


def digest(f):
    h = hashlib.sha256()
    for block in iter(lambda: f.read(1024 * 1024), b""):
        h.update(block)
    return h.hexdigest()


def regular(path):
    try:
        st = path.lstat()
        return stat.S_ISREG(st.st_mode) and not st.st_file_attributes & 1024 and st.st_nlink == 1
    except OSError:
        return False


def safe_dirs(stage, folder):
    while True:
        try:
            st = folder.lstat()
        except OSError:
            return False
        if not stat.S_ISDIR(st.st_mode) or st.st_file_attributes & 1024:
            return False
        if folder == stage:
            return True
        if folder.parent == folder:
            return False
        folder = folder.parent


def catalog(root):
    data = (root / "legacy-1.4.0.json").read_bytes()
    if hashlib.sha256(data).hexdigest() != LEDGER:
        raise ValueError("Unexpected legacy manifest")
    return json.loads(data)


def package(root):
    # Do not offer cleanup on a partial or mixed install.
    for name in ("python.exe", "stage_prepare_worker.py", "libzstd.dll", "requests.tsv",
                 "../StageOctoObjects.tsv", "../UI/index.html"):
        if not (root / name).stat().st_size:
            raise ValueError(name)
    lines = (root / "versions.tsv").read_text("ascii").splitlines()
    tag, sha, size, _ = lines[0].split()
    archive = root / "timelines.zip"
    with archive.open("rb") as f:
        if tag != "#stage-v1" or int(size) != archive.stat().st_size or digest(f) != sha:
            raise ValueError("Incomplete timeline archive")
    with ZipFile(archive) as z:
        targets = json.loads(z.read("targets.json"))
    if {r[0]:r[1] for r in map(str.split, lines[1:])} != {n:m["sha256"] for n,m in targets.items()}:
        raise ValueError("Timeline index mismatch")
    return targets


def metadata(library, file):
    if regular(file):
        return file.read_bytes()
    if os.path.lexists(file) or file.name not in library.entries:
        raise ValueError("Missing replacement data: " + file.name)
    return library.unpack(file.name)


def candidates(root, ledger):
    stage = root.parent
    assets = stage / "Assets"
    result = []
    for name, (size, sha, *_) in ledger.items():
        if name.endswith((".js", ".css", ".tracks.json", ".octo.tsv")):
            continue
        path = assets / name
        if (root / "Generated" / (name + ".stamp")).exists():
            continue
        if safe_dirs(stage, path.parent) and regular(path) and path.stat().st_size == size:
            result.append((path, size, sha))
    if not result:
        return []
    targets = package(root)
    from stage_resources import Library
    library = Library(assets)
    checked = {}
    for path, _, _ in result:
        name = path.name
        if name.endswith(".bundle") and name not in targets:
            manifest = assets / ledger[name][2]
            if manifest not in checked:
                rows = (line.split() for line in metadata(library, manifest).decode("utf-8-sig").splitlines())
                checked[manifest] = {r[0] for r in rows if len(r) == 4 and not r[1].startswith("local:")}
            if name not in checked[manifest]:
                raise ValueError("Missing replacement index for " + name)
        if name.endswith(".performance.json"):
            variant = assets / name.replace(".performance.json", ".vocal.json")
            base = assets / (name.split("-vocal-")[0] + ".performance.json")
            if json.loads(metadata(library,variant))["stage"] != json.loads(metadata(library,base))["stage"]:
                raise ValueError("Missing replacement profile")
    return result


def generated(root, keep=""):
    # Only consider receipts created by the Stage worker. An unknown file
    # in Assets, even a similarly named bundle, is never a cleanup target.
    state = root / "Generated"
    assets = root.parent / "Assets"
    if not safe_dirs(root.parent, state) or not safe_dirs(root.parent, assets):
        return []
    if b"--memory-v1" not in (root / "stage_prepare_worker.py").read_bytes():
        return []
    receipts = list(state.glob("*.bundle.stamp"))
    if not receipts:
        return []
    targets = package(root)
    requests = {r[1] for r in map(str.split, (root / "requests.tsv").read_text("ascii").splitlines()) if len(r)==7}
    history = {r[0]: set(r[3].split(",")) for r in map(str.split,
        (root / "versions.tsv").read_text("ascii").splitlines()[1:])}
    from stage_resources import Library
    library = Library(assets)
    from stage_cache_package import cached
    cache = root.parents[3] / "octo/v1/400"
    items = []
    for stamp in receipts:
        name = stamp.name[:-6]
        if name == keep or name not in targets or name not in requests or not regular(stamp):
            continue
        try:
            if stamp.stat().st_size > 160:
                continue
            raw = stamp.read_bytes()
            sha, size, ticks = raw.decode("ascii").split()
            meta = targets[name]
            if len(sha)!=64 or sha not in history[name] | {meta["sha256"]} or int(ticks)<=0 or int(size)<=0:
                continue
            path = assets / name
            receipt = (stamp, len(raw), hashlib.sha256(raw).hexdigest())
            if not os.path.lexists(path):
                items.append(receipt)
                continue
            if not regular(path) or path.stat().st_size != int(size):
                continue
            if sha == meta["sha256"] and int(size) != meta["bytes"]:
                continue
            for suffix in (".deps", ".octo.tsv"):
                metadata(library, assets / (name + suffix))
            if cached(cache, meta["ref"]) is None:
                continue
            items.append((path, int(size), sha, receipt))
        except (ValueError, OSError, KeyError, UnicodeError):
            continue
    return items


def redundant(root):
    from stage_resources import Library, NAME
    assets = root.parent / "Assets"
    if not safe_dirs(root.parent, assets) or not regular(assets / NAME):
        return []
    library = Library(assets)
    copies = []
    for name, (_, length, _, sha) in library.entries.items():
        path = assets / name
        if not regular(path) or path.stat().st_size != length:
            continue
        # Independently decompress and hash each replacement. The index alone
        # never authorizes deletion, and verify() hashes the loose file too.
        library.unpack(name)
        copies.append((path, length, sha))
    return copies


def release_items(root, keep=""):
    from stage_ui_resources import obsolete
    copies = redundant(root)
    ui = root.parent/"UI"
    if safe_dirs(root.parent, ui/"assets") and regular(ui/"index.html"):
        copies.extend(obsolete(ui, regular))
    ledger = catalog(root)
    # Old indexes can differ from their packed successors. Accept only exact
    # release bytes, after the corresponding new entry has decompressed.
    from stage_resources import Library, NAME
    assets = root.parent / "Assets"
    if safe_dirs(root.parent, assets) and regular(assets / NAME):
        library = Library(assets)
        for name, (size, sha, *_) in ledger.items():
            path = assets / name
            if name.endswith(".octo.tsv") and name in library.entries and regular(path):
                library.unpack(name)
                copies.append((path, size, sha))
    if safe_dirs(root.parent, ui/"assets") and regular(ui/"index.html"):
        from stage_ui_resources import active_assets
        try:
            active = active_assets(ui)
        except (OSError, ValueError):
            active = set()
        if active and all(regular(p) and p.stat().st_size for p in active):
            for name, (size, sha, *_) in ledger.items():
                path = ui/"assets"/name
                if name.endswith((".js", ".css")) and path not in active and regular(path):
                    copies.append((path, size, sha))
            copies.extend((p, *ledger[p.name]) for p, _, _ in list(copies)
                          if p.parent == ui and p.name.endswith(".tracks.json") and p.name in ledger)
    copies = list(dict.fromkeys(copies))
    names = {i[0] for i in copies}
    old = [i for i in candidates(root, ledger) if i[0].name != keep and i[0] not in names]
    return old + generated(root, keep) + copies


def verify(root, item, remove=False):
    path, size, sha, *receipt = item
    if not safe_dirs(root.parent, path.parent) or not regular(path):
        return None
    if receipt:
        stamp, length, expected = receipt[0]
        if not regular(stamp) or stamp.stat().st_size != length or hashlib.sha256(stamp.read_bytes()).hexdigest()!=expected:
            return None
    elif path.suffix == ".stamp":
        if os.path.lexists(root.parent / "Assets" / path.name[:-6]):
            return None
    elif (root / "Generated" / (path.name + ".stamp")).exists():
        return None
    # On confirmation hash and delete the same exclusive, non-following handle.
    h = k.CreateFileW(str(path), 0x80000000 | (0x10000 if remove else 0),
                      0 if remove else 1, None, 3, 0x00200000 | 0x08000000, None)
    if h == w.HANDLE(-1).value:
        raise c.WinError(c.get_last_error())
    try:
        fd = msvcrt.open_osfhandle(h, os.O_RDONLY | os.O_BINARY)
    except Exception:
        k.CloseHandle(w.HANDLE(h))
        raise
    with os.fdopen(fd, "rb") as f:
        st = os.fstat(fd)
        if st.st_size != size or st.st_nlink != 1 or digest(f) != sha:
            return None
        if remove:
            flag = c.c_ubyte(1)
            if not k.SetFileInformationByHandle(w.HANDLE(h), 4, c.byref(flag), 1):
                raise c.WinError(c.get_last_error())
        return size


def amount(n):
    return f"{n / 2**30:.2f} GiB" if n >= 2**30 else (f"{n / 2**20:.2f} MiB" if n >= 2**20 else f"{n:,} 字节")


TITLE = "GakuStage 插件 · 资源释放"



class Activation(c.Structure):
    _fields_ = [("size", w.DWORD), ("flags", w.DWORD), ("source", w.LPCWSTR),
                ("arch", w.WORD), ("lang", w.WORD), ("directory", w.LPCWSTR),
                ("resource", w.LPCWSTR), ("application", w.LPCWSTR), ("module", w.HMODULE)]


class Button(c.Structure):
    _pack_ = 1
    _fields_ = [("id", c.c_int), ("text", w.LPCWSTR)]


class TaskConfig(c.Structure):
    _pack_ = 1
    _fields_ = [
        ("size", w.UINT), ("parent", w.HWND), ("module", w.HMODULE),
        ("flags", w.UINT), ("common", w.UINT), ("title", w.LPCWSTR),
        ("icon", w.LPVOID), ("heading", w.LPCWSTR), ("body", w.LPCWSTR),
        ("count", w.UINT), ("buttons", c.POINTER(Button)), ("default", c.c_int),
        ("radios", w.UINT), ("radioButtons", w.LPVOID), ("defaultRadio", c.c_int),
        ("check", w.LPCWSTR), ("details", w.LPCWSTR), ("less", w.LPCWSTR),
        ("more", w.LPCWSTR), ("footerIcon", w.LPVOID), ("footer", w.LPCWSTR),
        ("callback", w.LPVOID), ("data", c.c_ssize_t), ("width", w.UINT)]


def enable_dpi():
    # This helper is a separate process. Never change the game's DPI context.
    user = c.windll.user32
    try:
        if user.SetThreadDpiAwarenessContext(w.HANDLE(-4)):  # Per-monitor v2
            return
    except AttributeError:
        pass
    user.SetProcessDPIAware()


def task_dialog(heading, body, ask, callback=None):
    # The private Python host has no Common Controls v6 manifest of its own.
    manifest = b'''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
<dependency><dependentAssembly><assemblyIdentity type="win32"
name="Microsoft.Windows.Common-Controls" version="6.0.0.0" processorArchitecture="*"
publicKeyToken="6595b64144ccf1df" language="*"/></dependentAssembly></dependency></assembly>'''
    with tempfile.TemporaryDirectory(dir=ROOT / "Generated") as folder:
        path = Path(folder) / "dialog.manifest"
        path.write_bytes(manifest)
        context = Activation(size=c.sizeof(Activation), source=str(path))
        k.CreateActCtxW.restype = w.HANDLE
        handle = w.HANDLE(k.CreateActCtxW(c.byref(context)))
        if handle.value == w.HANDLE(-1).value:
            raise c.WinError(c.get_last_error())
        cookie = c.c_size_t()
        try:
            if not k.ActivateActCtx(handle, c.byref(cookie)):
                raise c.WinError(c.get_last_error())
            try:
                controls = c.WinDLL("comctl32.dll")
                buttons = ((Button * 2)(Button(100, "立即清理"), Button(2, "暂不清理"))
                           if ask else (Button * 1)(Button(1, "完成")))
                config = TaskConfig(size=c.sizeof(TaskConfig), flags=8, title=TITLE,
                                    heading=heading, body=body, count=len(buttons), buttons=buttons,
                                    default=2 if ask else 1, width=230,
                                    callback=c.cast(callback, w.LPVOID) if callback else None)
                pressed = c.c_int()
                hr = controls.TaskDialogIndirect(c.byref(config), c.byref(pressed), None, None)
                if hr < 0:
                    raise OSError(f"TaskDialogIndirect {hr:#x}")
                return ask and pressed.value == 100
            finally:
                k.DeactivateActCtx(0, cookie)
        finally:
            k.ReleaseActCtx(handle)


def dialog(text, ask=False):
    enable_dpi()
    heading, _, body = text.partition("\n")
    try:
        return task_dialog(heading, body, ask)
    except (AttributeError, OSError):
        if ask:
            text += "\n\n是否立即清理？"
        flags = 0x10000 | 0x40000 | (0x124 if ask else 0x40)
        return c.windll.user32.MessageBoxW(None, text, TITLE, flags) == 6


def cleanup_message(count, total, timelines=0, copies=0):
    return (f"可清理 {count} 个文件，预计释放 {amount(total)}\n"
            f"其中有 {copies} 份已合并的重复配置和索引，{timelines} 份可重建时间轴。\n"
            "确认后永久删除所列副本和旧版残留，保留资源库、外置舞台、个人设置和游戏缓存。\n\n"
            "Stage 按需读取资源库，并在内存中还原时间轴。")


def snapshot(root):
    # Directory metadata only. No recursion into Octo or external stages.
    fingerprint = hashlib.sha256(b"stage-release-v4")
    for folder in (root.parent/"Assets", root.parent/"UI", root.parent/"UI/assets", root/"Generated", root):
        if not safe_dirs(root.parent, folder):
            continue
        rows = []
        with os.scandir(folder) as files:
            for f in files:
                if folder == root/"Generated" and not f.name.endswith(".stamp"):
                    continue
                if f.is_file(follow_symlinks=False):
                    st = f.stat(follow_symlinks=False)
                    rows.append((f.name, st.st_size, st.st_mtime_ns))
        fingerprint.update(json.dumps(sorted(rows)).encode())
    return fingerprint.hexdigest()


def run(root, prompt=dialog, alive=lambda: True, manual=False, keep=""):
    state = root / "Generated"
    state.mkdir(exist_ok=True)
    if not safe_dirs(root.parent, state):
        return
    before = snapshot(root)
    marker = state / DONE
    if not manual and regular(marker):
        try:
            previous = json.loads(marker.read_bytes())
            if isinstance(previous, dict) and previous.get("snapshot") == before:
                return
        except (OSError, ValueError):
            pass
    items = release_items(root, keep)
    eligible = []
    skipped = 0
    for item in items:
        if not alive():
            return
        try:
            if verify(root, item) is not None:
                eligible.append(item)
        except OSError:
            skipped += 1
    freed = 0
    count = 0
    if eligible:
        total = sum(i[1] for i in eligible)
        from stage_resources import Library, NAME
        assets = root.parent / "Assets"
        keys = Library(assets).entries if regular(assets / NAME) else {}
        message = cleanup_message(len(eligible), total, sum(len(i)==4 for i in eligible),
                                  sum(i[0].name in keys or i[0].name.endswith(".tracks.json") for i in eligible))
        if not alive():
            return
        answer = prompt(message, True)
        if not answer or not alive():
            return
        # Exclude replacement/update races from the final recheck through deletion.
        import contextlib
        with contextlib.ExitStack() as hold:
            if keys:
                handle = k.CreateFileW(str(assets / NAME), 0x80000000, 1, None, 3, 0x00200000, None)
                if handle == w.HANDLE(-1).value:
                    raise c.WinError(c.get_last_error())
                hold.callback(k.CloseHandle, w.HANDLE(handle))
            ui = root.parent/"UI"
            if any(ui in item[0].parents for item in eligible):
                for path in (ui/"index.html", ui/"tracks.bin"):
                    if regular(path):
                        handle = k.CreateFileW(str(path), 0x80000000, 1, None, 3, 0x00200000, None)
                        if handle == w.HANDLE(-1).value:
                            raise c.WinError(c.get_last_error())
                        hold.callback(k.CloseHandle, w.HANDLE(handle))
            remaining = set(release_items(root, keep))
            for item in eligible:
                if not alive():
                    return
                try:
                    size = verify(root, item, True) if item in remaining else None
                except OSError:
                    size = None
                if size is None:
                    skipped += 1
                else:
                    freed += size
                    count += 1
                    if len(item) == 4:
                        try:
                            freed += verify(root, item[3], True) or 0
                        except OSError:
                            skipped += 1
        prompt(f"清理完成\n已清理 {count} 个文件，合计 {amount(freed)}。" +
               (f"\n已跳过 {skipped} 个被占用或发生变化的文件。" if skipped else ""))
    elif manual and alive():
        prompt("暂时没有可释放的资源\n" +
               ("部分文件正在使用，请稍后重试。" if skipped else "已保留现有资源、设置和游戏缓存。"))
    if not skipped and not keep and alive():
        with tempfile.NamedTemporaryFile(dir=state, delete=False) as f:
            f.write(json.dumps(dict(removed=count, bytes=freed, snapshot=before if not count else None)).encode())
        os.replace(f.name, state / DONE)


if __name__ == "__main__":
    manual = "--manual" in sys.argv
    parent = k.OpenProcess(0x100000, False, int(sys.argv[1]))
    if parent:
        c.set_last_error(0)
        mutex = k.CreateMutexW(None, False, "Local\\GakuStageLegacy140-" + hashlib.sha256(str(ROOT).lower().encode()).hexdigest())
        if mutex and c.get_last_error() != 183:
            try:
                run(ROOT, manual=manual, keep=next((x[7:] for x in sys.argv if x.startswith("--keep=")), ""), alive=lambda: k.WaitForSingleObject(w.HANDLE(parent), 0) == 258)
            except Exception as error:
                if manual:
                    dialog("暂时无法检查资源\n请确认 Stage 安装包完整，并检查目录访问权限。")
                print(error, file=sys.stderr)
        elif manual:
            dialog("正在检查资源\n请先处理已打开的清理窗口，或等待检查结束。")

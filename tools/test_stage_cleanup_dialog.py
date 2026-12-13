"""Smoke test native dialog layout on an isolated, non-interactive desktop."""
from pathlib import Path
import os
import sys
import ctypes as c
from ctypes import wintypes as w
import uuid

sys.path.insert(0, str(Path(__file__).resolve().parent))
import stage_legacy_cleanup as legacy
u = c.windll.user32
u.CreateDesktopW.restype = w.HANDLE
desktop = u.CreateDesktopW("stage-test-" + uuid.uuid4().hex, None, None, 0, 0x1ff, None)
assert desktop and u.SetThreadDesktop(w.HANDLE(desktop))
legacy.enable_dpi()
u.GetThreadDpiAwarenessContext.restype = w.HANDLE
assert u.AreDpiAwarenessContextsEqual(w.HANDLE(u.GetThreadDpiAwarenessContext()), w.HANDLE(-4))
legacy.ROOT = Path(__file__).resolve().parents[1] / 'build/stage-cleanup/fixture/GakuStage/Prepare'
(legacy.ROOT/'Generated').mkdir(exist_ok=True)
notify = c.WINFUNCTYPE(c.c_long, w.HWND, w.UINT, w.WPARAM, w.LPARAM, c.c_ssize_t)
seen = []

@notify
def created(hwnd, msg, wp, lp, data):
    if msg == 0:
        hwnd = w.HWND(hwnd)
        r = w.RECT()
        u.GetWindowRect(hwnd, c.byref(r))
        title = c.create_unicode_buffer(128)
        u.GetWindowTextW(hwnd, title, 128)
        seen.append((title.value, u.GetDpiForWindow(hwnd), r.right-r.left, r.bottom-r.top))
        u.PostMessageW(hwnd, 0x400+102, 2 if len(seen)<=2 else 1, 0)
    return 0

for ask in [True,True,False]:
    heading, body = legacy.cleanup_message(3,7409123).split("\n",1)
    result = legacy.task_dialog(heading, body, ask, created)
    print(seen[-1],result,flush=True)
    assert seen[-1][0]=='GakuStage 插件 · 资源释放'
    assert result is False
print("PASS")

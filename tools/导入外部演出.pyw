"""Windows entry point for importing a folder or ZIP into a new GakuStage package."""
from pathlib import Path
import os
import subprocess
import sys
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

here = Path(__file__).resolve().parent
library = Path("G:/Game/Normal/gakumas/GakuLoader/plugins/GakuStage/ExternalStage")
window = tk.Tk()
window.title("GakuStage · 导入外部演出")
window.geometry("640x385")
frame = ttk.Frame(window,padding=20)
frame.pack(fill="both",expand=True)
frame.columnconfigure(0,weight=1)
source = tk.StringVar()
name = tk.StringVar()
timeline = tk.BooleanVar()
status = tk.StringVar(value="已带 stage.json 的演出会保留原始结构。")
def choose(zip_file):
    path = (filedialog.askopenfilename(filetypes=[("演出压缩包","*.zip")]) if zip_file else filedialog.askdirectory())
    if path:
        source.set(path)
        name.set(Path(path).stem if zip_file else Path(path).name)
def finish():
    if process.poll() is None:
        window.after(250,finish)
        return
    button.state(["!disabled"])
    if process.returncode:
        detail=log.read_text(encoding="utf8",errors="replace").strip().splitlines()
        status.set("导入未完成。请检查所选目录和场景格式。")
        messagebox.showerror("导入未完成",detail[-1][:420] if detail else str(log))
    else:
        status.set("已导入。在游戏的外部舞台页点击「刷新目录」。")
        os.startfile(str(destination))
def start():
    global process, log, destination
    package=name.get().strip()
    if not source.get() or not package or package in (".","..") or package.endswith(".") or Path(package).is_reserved() or any(ch in package for ch in '/\\:*?"<>|'):
        messagebox.showwarning("检查输入","请选择资源并填写有效的新目录名。")
        return
    destination=library/package
    if destination.exists():
        messagebox.showwarning("同名目录","为保留已有演出，请换一个目录名。")
        return
    try:
        work=here.parent/"build"/"show-import"
        work.mkdir(parents=True,exist_ok=True)
        log=work/f"import-{os.getpid()}.log"
        args=[sys.executable,"-X","utf8","-B",str(here/"import_show.py"),source.get(),str(destination)]
        if timeline.get(): args.append("--timeline")
        with log.open("wb") as stream:
            process=subprocess.Popen(args,cwd=work,stdout=stream,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW,
                env={**os.environ,"TMP":str(work),"TEMP":str(work)})
    except OSError as error:
        messagebox.showerror("导入失败",str(error))
        return
    button.state(["disabled"])
    status.set("正在检查场景并准备轨道，请稍候…")
    window.after(250,finish)
ttk.Label(frame,text="导入整套演出",font=("Microsoft YaHei UI",16,"bold")).grid(row=0,column=0,sticky="w")
ttk.Label(frame,text="可选已打包演出，或含 Unity 场景、动作、镜头和音频的素材目录。").grid(row=1,column=0,columnspan=3,sticky="w",pady=10)
ttk.Entry(frame,textvariable=source).grid(row=2,column=0,sticky="ew")
ttk.Button(frame,text="选择目录",command=lambda:choose(False)).grid(row=2,column=1,padx=5)
ttk.Button(frame,text="选择 ZIP",command=lambda:choose(True)).grid(row=2,column=2)
ttk.Label(frame,text="新演出目录名").grid(row=3,column=0,sticky="w",pady=(14,5))
ttk.Entry(frame,textvariable=name).grid(row=4,column=0,sticky="ew")
ttk.Checkbutton(frame,text="播放场景自带的 Unity 时间轴（无清单时使用）",variable=timeline).grid(row=5,column=0,columnspan=3,sticky="w",pady=14)
ttk.Label(frame,text=str(library),wraplength=570).grid(row=6,column=0,columnspan=3,sticky="w")
ttk.Label(frame,textvariable=status,wraplength=400).grid(row=7,column=0,sticky="w",pady=18)
button=ttk.Button(frame,text="开始导入",command=start)
button.grid(row=7,column=1,columnspan=2,sticky="e")
window.mainloop()

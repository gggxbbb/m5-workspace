import asyncio
import csv
import os
import queue
import threading
import tkinter as tk
from dataclasses import astuple
from datetime import datetime
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

import matplotlib
matplotlib.use("TkAgg")
import numpy as np
from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg, NavigationToolbar2Tk
from matplotlib.figure import Figure

from motion import LIMIT, SCALE, diagnose, first_limit_us, navigate, signals
from transport import META, Record, monitor


STORE = Path(os.environ["LOCALAPPDATA"]) / "ThrowTrainer" / "records"
COLORS = ("#087d76", "#bc641c", "#596ac9")
matplotlib.rcParams.update({"font.sans-serif": ["Microsoft YaHei", "DejaVu Sans"],
                            "axes.unicode_minus": False, "font.size": 9,
                            "axes.edgecolor": "#b9c9ca", "axes.labelcolor": "#344c50"})


class Window:
    def __init__(self, root):
        self.root = root
        root.title("StickS3 · 投掷记录")
        root.geometry("1030x770")
        root.minsize(810, 620)
        root.configure(bg="#edf3f2")
        root.protocol("WM_DELETE_WINDOW", self.close)
        style = ttk.Style(root)
        style.theme_use("clam")
        style.configure(".", font=("Microsoft YaHei UI", 10))
        style.configure("TFrame", background="#edf3f2")
        style.configure("TLabel", background="#edf3f2", foreground="#20393c")
        style.configure("TButton", padding=(10, 5))
        style.configure("TNotebook.Tab", padding=(16, 7))
        self.events = queue.Queue()
        self.stop = threading.Event()
        self.worker = None
        self.selection = None
        self.closing = False
        STORE.mkdir(parents=True, exist_ok=True)
        self.files = sorted(STORE.glob("*.npz"), reverse=True)
        body = ttk.Frame(root, padding=14)
        body.pack(fill="both", expand=True)
        bar = ttk.Frame(body)
        bar.pack(fill="x")
        ttk.Label(bar, text="投掷记录", font=("Microsoft YaHei UI", 18, "bold")).pack(side="left")
        self.state = tk.StringVar(value="尚未连接")
        self.connect = ttk.Button(bar, text="连接设备", command=self.toggle)
        self.connect.pack(side="right")
        ttk.Label(bar, textvariable=self.state, padding=(10, 0)).pack(side="right")
        self.live = tk.StringVar(value="等候六轴读数")
        ttk.Label(body, textvariable=self.live, padding=(0, 9)).pack(anchor="w")
        row = ttk.Frame(body)
        row.pack(fill="x", pady=(0, 6))
        self.listing = ttk.Combobox(row, state="readonly", width=39)
        self.listing.pack(side="left")
        self.listing.bind("<<ComboboxSelected>>", lambda _: self.show(self.listing.current()))
        self.export = ttk.Button(row, text="导出 CSV", command=self.export_csv, state="disabled")
        self.export.pack(side="right")
        self.diagnosis = tk.StringVar(value="握住设备，按住 A 开始记录，松开后自动读取。")
        ttk.Label(body, textvariable=self.diagnosis, wraplength=835, padding=(0, 8)).pack(anchor="w")
        self.notebook = ttk.Notebook(body)
        self.notebook.pack(fill="both", expand=True)
        self.navfig, self.navcanvas = self.chart("惯导轨迹")
        self.rawfig, self.rawcanvas = self.chart("六轴原始读数")
        self.navfig.add_subplot(121, projection="3d").set(xlabel="X (m)", ylabel="Y (m)", zlabel="Z (m)")
        self.navfig.add_subplot(122).set(xlabel="按下 A 后的时间 (s)", ylabel="速度 (m/s)")
        self.summary = tk.StringVar(value="起手位置为原点，Z 轴向上。")
        ttk.Label(body, textvariable=self.summary, padding=(0, 7)).pack(anchor="w")
        self.refresh_list()
        if self.files:
            self.show(0)
        root.after(100, self.poll)
        root.after(150, self.toggle)

    def chart(self, title):
        tab = ttk.Frame(self.notebook)
        self.notebook.add(tab, text=title)
        fig = Figure(figsize=(9, 4), constrained_layout=True, facecolor="white")
        canvas = FigureCanvasTkAgg(fig, master=tab)
        NavigationToolbar2Tk(canvas, tab, pack_toolbar=False).pack(side="bottom", fill="x")
        canvas.get_tk_widget().pack(fill="both", expand=True)
        return fig, canvas

    def toggle(self):
        if self.worker and self.worker.is_alive():
            self.stop.set()
            self.connect.configure(state="disabled")
            self.state.set("正在断开")
            return
        self.stop.clear()
        ids = {int(p.stem.rsplit("-", 1)[1], 16) for p in self.files}
        self.worker = threading.Thread(target=self.receive, args=(ids,), daemon=True)
        self.worker.start()
        self.connect.configure(text="断开连接")

    def receive(self, ids):
        def emit(kind, data):
            if kind == "capture":
                address, meta, frames = data
                path = STORE / f"{datetime.now():%Y%m%d-%H%M%S-%f}-{meta.id:08x}.npz"
                with path.with_suffix(".part").open("wb") as file:
                    np.savez_compressed(file, frames=frames, device=address,
                                        meta=np.frombuffer(META.pack(*astuple(meta)), dtype=np.uint8))
                path.with_suffix(".part").replace(path)
                data = path
            self.events.put((kind, data))
        try:
            asyncio.run(monitor(emit, self.stop, ids))
        except Exception as exc:
            emit("error", f"连接或读取失败 · {exc}")
        finally:
            emit("stopped", None)

    def close(self):
        self.closing = True
        self.stop.set()
        self.root.destroy()

    def poll(self):
        while not self.events.empty():
            kind, data = self.events.get()
            if kind in ("state", "error"):
                self.state.set(data)
            elif kind == "stopped":
                self.connect.configure(text="连接设备", state="normal")
                if self.stop.is_set():
                    self.state.set("已断开")
            elif kind == "capture":
                self.files.insert(0, data)
                self.refresh_list()
                self.show(0)
            elif kind == "live":
                active, frames = data
                if len(frames):
                    raw = frames[-1]["raw"] * SCALE
                    a = "  ".join(f"{v:+.2f}" for v in raw[:3])
                    w = "  ".join(f"{v:+.1f}" for v in raw[3:])
                    self.live.set(f"{'正在记录' if active else '实时读数'}     加速度 XYZ  {a} g      转速 XYZ  {w} °/s")
        if not self.closing:
            self.root.after(90, self.poll)

    def refresh_list(self):
        self.listing.configure(values=[f"接收于 {p.stem[:8]}  {p.stem[9:11]}:{p.stem[11:13]}:{p.stem[13:15]}   ·   {p.stem[-8:]}" for p in self.files])
        if not self.files:
            self.listing.set("等候第一次按住 A 的记录")

    def show(self, index):
        self.listing.current(index)
        with np.load(self.files[index], allow_pickle=False) as data:
            frames = data["frames"]
            meta = Record(*META.unpack(data["meta"].tobytes()))
        nav = navigate(frames, meta.release_us, bool(meta.truncated), meta.ready_us)
        self.selection = frames, meta, nav
        self.export.configure(state="normal")
        self.diagnosis.set(diagnose(frames, meta.release_us, meta.limit_us))
        limit_us = first_limit_us(frames, meta.limit_us)
        t, values = signals(frames)
        self.rawfig.clear()
        axes = self.rawfig.subplots(2, 1, sharex=True)
        for ax, offset, unit in zip(axes, (0, 3), ("加速度 (g)", "转速 (°/s)")):
            valid = np.isfinite(values[:, offset])
            for i, color in enumerate(COLORS):
                ax.plot(t[valid], values[valid, offset+i], lw=1.2, color=color, label="XYZ"[i])
            for level in (-LIMIT[offset], LIMIT[offset]):
                ax.axhline(level, color="#b77979", ls=":", lw=.9)
            for us, label, color in [(0, "按下", "#405258"), (meta.release_us, "松键", "#13866f"),
                                      (limit_us, "首次超限", "#be4439")]:
                if us >= 0:
                    ax.axvline(us * 1e-6, ls="--", lw=1, color=color, label=label)
            ax.legend(loc="upper right", ncols=6, fontsize=8)
            ax.set_ylabel(unit)
            ax.grid(alpha=.16)
        axes[-1].set_xlabel("相对按下 A 的时间 (s)")
        self.rawcanvas.draw_idle()
        self.navfig.clear()
        orbit = self.navfig.add_subplot(121, projection="3d")
        speed = self.navfig.add_subplot(122)
        orbit.set(xlabel="X (m)", ylabel="Y (m)", zlabel="Z (m)")
        speed.set(xlabel="相对按下 A 的时间 (s)", ylabel="速度 (m/s)")
        summary = nav.note
        if len(nav.t):
            p = nav.position
            orbit.plot(*p.T, color=COLORS[0], lw=2)
            orbit.scatter(*p[0], color="#243b40", label="按下")
            orbit.scatter(*p[-1], color=COLORS[1], label="松键" if nav.t[-1] == meta.release_us * 1e-6 else "有效终点")
            center = (p.max(axis=0) + p.min(axis=0)) / 2
            half = max(.03, np.ptp(p, axis=0).max() * .56)
            for setter, c in zip((orbit.set_xlim, orbit.set_ylim, orbit.set_zlim), center):
                setter(c-half, c+half)
            orbit.set_box_aspect((1, 1, 1))
            orbit.legend(loc="upper left", fontsize=8)
            magnitude = np.linalg.norm(nav.velocity, axis=1)
            speed.plot(nav.t, magnitude, color=COLORS[0], lw=1.8)
            speed.grid(alpha=.2)
            summary += f"   ·   有效段位移 {np.linalg.norm(p[-1]):.2f} m   ·   峰值速度 {magnitude.max():.2f} m/s"
        if np.isfinite(meta.distance):
            summary += f"   ·   松键投距 {meta.distance:.1f} m"
        self.summary.set(summary)
        self.navcanvas.draw_idle()
        self.notebook.select(1 if limit_us >= 0 else 0)

    def export_csv(self):
        frames, meta, nav = self.selection
        dest = filedialog.asksaveasfilename(defaultextension=".csv", filetypes=[("CSV", "*.csv")],
                                            initialfile=f"throw-{meta.id:08x}.csv")
        if not dest:
            return
        t, values = signals(frames)
        states = {round(time * 1e6): [*p, *v, *q] for time, p, v, q in zip(nav.t, nav.position, nav.velocity, nav.quaternion)}
        readings = {int(f["us"]): list(row) for f, row in zip(frames, values)}
        try:
            with open(dest, "w", encoding="utf-8-sig", newline="") as out:
                writer = csv.writer(out)
                writer.writerow("time_us,event,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps,x_m,y_m,z_m,vx_mps,vy_mps,vz_mps,qx,qy,qz,qw".split(","))
                events = {0: "press"}
                for stamp, label in ((meta.ready_us, "ready"), (meta.release_us, "release"),
                                     (first_limit_us(frames, meta.limit_us), "limit")):
                    if stamp >= 0:
                        events[stamp] = (events.get(stamp, "") + " " + label).strip()
                for us in sorted(readings.keys() | states.keys() | events.keys()):
                    row = readings.get(us, [np.nan] * 6)
                    writer.writerow([us, events.get(us, ""), *[v if np.isfinite(v) else "" for v in row],
                                     *states.get(us, [""] * 10)])
        except OSError as exc:
            messagebox.showerror("导出失败", str(exc))


if __name__ == "__main__":
    root = tk.Tk()
    Window(root)
    root.mainloop()

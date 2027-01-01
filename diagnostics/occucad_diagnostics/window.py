# SPDX-License-Identifier: LGPL-2.1-or-later
"""The window. All work with the headset is in other threads, and sends its results through a queue."""
import pathlib
import queue
import re
import subprocess
import tempfile
import threading
import tkinter as tk
from tkinter import filedialog, font, messagebox, ttk

from . import VERSION, adb, report

MAX_LINES = 5000
BG, FIELD, TEXT, DIM = "#1e2127", "#14161a", "#e6e6e6", "#9aa3b0"
GOOD, WARN, BAD = "#7fd18b", "#f0b64e", "#ff7b72"


class Window(tk.Tk):
    def __init__(self, watch=True):
        super().__init__(className="occucad-diagnostics")
        self.title("OccuCAD diagnostics")
        self.geometry("1000x680")
        self.minsize(720, 460)
        self.configure(bg=BG)
        self.events = queue.Queue()
        self.device = None
        self.recorder = None
        self.record_file = None
        self.busy = False
        self._closing = threading.Event()
        self._style()
        self._build()
        self._state(None, "Looking for the headset")
        self.protocol("WM_DELETE_WINDOW", self._close)
        if watch:
            threading.Thread(target=self._watch, daemon=True).start()
        self.after(100, self._read_events)

    # ---- Appearance ----
    def _style(self):
        font.nametofont("TkDefaultFont").configure(size=11)
        self.mono = font.nametofont("TkFixedFont").copy()
        self.mono.configure(size=10)
        self.big = font.nametofont("TkDefaultFont").copy()
        self.big.configure(size=15, weight="bold")
        s = ttk.Style(self)
        s.theme_use("clam")
        s.configure(".", background=BG, foreground=TEXT, fieldbackground=FIELD, bordercolor="#3a3f4a", lightcolor=BG, darkcolor=BG, troughcolor=FIELD)
        s.configure("TButton", background="#343a46", padding=(16, 9), borderwidth=0)
        s.map("TButton", background=[("disabled", "#262a32"), ("active", "#434b5a")], foreground=[("disabled", "#6b7280")])
        s.configure("Main.TButton", background="#2f6fd0", foreground="#ffffff")
        s.map("Main.TButton", background=[("disabled", "#262a32"), ("active", "#3c7fe4")], foreground=[("disabled", "#6b7280")])
        s.map("TCheckbutton", background=[("active", BG)])
        s.configure("TScrollbar", background="#343a46", arrowcolor=DIM, borderwidth=0)
        s.map("TScrollbar", background=[("disabled", FIELD), ("active", "#434b5a")], arrowcolor=[("disabled", FIELD)])
        s.configure("TNotebook", borderwidth=0)
        s.configure("TNotebook.Tab", background="#262a32", foreground=DIM, padding=(16, 7))
        s.map("TNotebook.Tab", padding=[("selected", (16, 7))], background=[("selected", FIELD)], foreground=[("selected", TEXT)])

    def _build(self):
        head = ttk.Frame(self, padding=(18, 14, 18, 6))
        head.pack(fill="x")
        self.dot = tk.Label(head, text="●", bg=BG, font=self.big)
        self.dot.grid(row=0, column=0, padx=(0, 8))
        self.name = ttk.Label(head, font=self.big)
        self.name.grid(row=0, column=1, sticky="w")
        self.help = ttk.Label(head, foreground=DIM, justify="left")
        self.help.grid(row=1, column=1, sticky="w")
        bar = ttk.Frame(self, padding=(18, 6))
        bar.pack(fill="x")
        self.get = ttk.Button(bar, text="Get report", style="Main.TButton", command=self._get)
        self.record = ttk.Button(bar, text="Start recording", command=self._record)
        self.get.pack(side="left")
        self.record.pack(side="left", padx=8)
        ttk.Button(bar, text="Open report", command=self._open).pack(side="left")
        ttk.Button(bar, text="Show folder", command=self._folder).pack(side="left", padx=8)
        self.parts = tk.BooleanVar(value=False)
        ttk.Checkbutton(bar, text="Include my saved parts", variable=self.parts).pack(side="left", padx=8)
        self.status = ttk.Label(self, padding=(18, 6, 18, 10), foreground=DIM)
        self.status.pack(side="bottom", fill="x")
        self.tabs = ttk.Notebook(self)
        self.tabs.pack(fill="both", expand=True, padx=18, pady=(6, 0))
        self.summary = self._text("Report")
        self.live = self._text("Live messages")
        self.live.tag_configure("bad", foreground=BAD)
        self.live.tag_configure("warn", foreground=WARN)
        self.summary.tag_configure("h1", font=self.big, spacing3=6)
        self.summary.tag_configure("h2", font=(self.big.actual("family"), 12, "bold"), spacing1=10, spacing3=4)
        self.summary.tag_configure("problem", font="TkDefaultFont", foreground=WARN, lmargin2=26)
        self.summary.tag_configure("body", font="TkDefaultFont")
        self.show("\n".join([
            "# How to get data", "",
            "1. Connect the headset with the USB cable and accept the message in the headset.",
            "2. Push \"Get report\" after a problem. The report has the log of the app, the errors, the frame rate and the reason if the app stopped.",
            "3. To see all messages of one test, push \"Start recording\", use OccuCAD in the headset, then push \"Stop recording\".", "",
            f"The report is a zip file in {report.FOLDER}. This program does not send it. Examine it before you give it to other persons."]))

    def _text(self, title):
        frame = ttk.Frame(self.tabs)
        t = tk.Text(frame, bg=FIELD, fg=TEXT, font=self.mono, relief="flat", wrap="word", padx=14, pady=10, insertbackground=TEXT, state="disabled", highlightthickness=0)
        bar = ttk.Scrollbar(frame, command=t.yview)
        t.configure(yscrollcommand=bar.set)
        bar.pack(side="right", fill="y")
        t.pack(fill="both", expand=True)
        self.tabs.add(frame, text=title)
        return t

    def show(self, markdown):
        """Shows the summary. The tables get columns of equal width."""
        t = self.summary
        t.configure(state="normal")
        t.delete("1.0", "end")
        lines = markdown.split("\n")
        i = 0
        while i < len(lines):
            line = lines[i]
            if line.startswith("|"):
                j = i
                while j < len(lines) and lines[j].startswith("|"):
                    j += 1
                rows = [[c.strip().replace("\\|", "|") for c in re.split(r"(?<!\\)\|", x)[1:-1]] for n, x in enumerate(lines[i:j]) if n != 1]
                self._table(t, rows)
                i = j
                continue
            tag = "h1" if line.startswith("# ") else "h2" if line.startswith("## ") else "problem" if re.match(r"\d+\. \S", line) and "## Problems" in markdown else "body"
            t.insert("end", line.lstrip("# ").replace("`", "") + "\n" if tag != "body" else line.replace("`", "") + "\n", tag)
            i += 1
        t.configure(state="disabled")

    @staticmethod
    def _table(t, rows):
        if len(rows) < 2:
            return
        wide = rows[0][0] == "Start" and len(rows[0]) > 6    # Many columns: turn the table of the starts, so that it fits in the window.
        if wide:
            rows = [list(c) for c in zip(*[rows[0]] + rows[1:5])]
        size = [max(len(r[c]) for r in rows) for c in range(len(rows[0]))]
        for r in rows:
            t.insert("end", "  ".join(v.ljust(size[c]) if c < len(r) - 1 else v for c, v in enumerate(r)) + "\n")

    # ---- State ----
    def _state(self, device, text):
        self.device = device
        self.name.configure(text=(device["model"] or "Headset") if device else "Not connected")
        self.dot.configure(fg=GOOD if device else WARN)
        self.help.configure(text=text or "Connected")
        self._buttons()

    def _buttons(self):
        ready = self.device is not None and not self.busy
        self.get.configure(state="normal" if ready and not self.recorder else "disabled")
        self.record.configure(state="normal" if (ready or self.recorder) and not self.busy else "disabled", text="Stop recording" if self.recorder else "Start recording")

    def _watch(self):
        last = None
        while not self._closing.is_set():
            try:
                now = adb.choose(adb.devices())
            except adb.Error as e:
                now = (None, str(e))
            if now != last:
                self.events.put(("state", now))
                last = now
            self._closing.wait(2)

    def _read_events(self):
        for _ in range(500):   # A long log must not stop the window.
            try:
                kind, value = self.events.get_nowait()
            except queue.Empty:
                break
            if kind == "state":
                self._state(*value)
            elif kind == "status":
                self.status.configure(text=value)
            elif kind == "line":
                self._line(value)
            elif kind == "done":
                self._done(*value)
            elif kind == "failed":
                self.busy = False
                self._buttons()
                self.status.configure(text="The report is not complete.")
                messagebox.showerror("OccuCAD diagnostics", value, parent=self)
        self.after(100, self._read_events)

    def _line(self, line):
        t = self.live
        end = t.yview()[1] >= 0.999
        level = line[31:32] if len(line) > 31 else ""
        t.configure(state="normal")
        t.insert("end", line + "\n", "bad" if "ERROR" in line or level in ("E", "F") else "warn" if level == "W" else "")
        if int(t.index("end").split(".")[0]) > MAX_LINES:
            t.delete("1.0", "500.0")
        t.configure(state="disabled")
        if end:
            t.see("end")

    # ---- Buttons ----
    def _get(self, recording=None, recorder=None):
        self.busy = True
        self._buttons()
        serial, parts = self.device["serial"] if self.device else self._serial, self.parts.get()

        def work():
            try:
                if recorder:
                    recorder.stop()
                self.events.put(("done", report.make(serial, with_parts=parts, recording=recording, step=lambda s: self.events.put(("status", s)))))
            except (adb.Error, OSError) as e:
                self.events.put(("failed", str(e) + (f"\n\nThe recording is in {recording}." if recording else "")))
        threading.Thread(target=work, daemon=True).start()

    def _done(self, path, text):
        self.busy = False
        if self.record_file:
            self.record_file.unlink(missing_ok=True)
            self.record_file = None
        self._buttons()
        self.show(text)
        self.tabs.select(0)
        self.status.configure(text=f"Report: {path}")

    def _record(self):
        if self.recorder:
            recorder, self.recorder = self.recorder, None
            self.status.configure(text="The recording stopped")
            self._get(self.record_file, recorder)
            return
        handle, name = tempfile.mkstemp(prefix="occucad-recording-", suffix=".txt")
        open(handle, "w").close()
        self.record_file = pathlib.Path(name)
        self._serial = self.device["serial"]
        self.recorder = adb.Recorder(self._serial, self.record_file, lambda s: self.events.put(("line", s)), lambda s: self.events.put(("status", s)))
        self.recorder.start()
        self.status.configure(text="The recording starts")
        self.tabs.select(1)
        self._buttons()

    def _open(self):
        name = filedialog.askopenfilename(parent=self, initialdir=report.FOLDER if report.FOLDER.is_dir() else pathlib.Path.home(), filetypes=[("Reports and logs", "*.zip *.txt *.log"), ("All files", "*")])
        if name:
            self.open(name)

    def open(self, name):
        try:
            self.show(report.read(name))
            self.tabs.select(0)
            self.status.configure(text=str(name))
        except (adb.Error, OSError, ValueError) as e:
            messagebox.showerror("OccuCAD diagnostics", str(e), parent=self)

    def _folder(self):
        report.FOLDER.mkdir(parents=True, exist_ok=True)
        try:
            subprocess.Popen(["xdg-open", str(report.FOLDER)], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except OSError:
            self.status.configure(text=f"The reports are in {report.FOLDER}")

    def _close(self):
        if self.recorder and not messagebox.askyesno("OccuCAD diagnostics", "A recording is on. Close the program and remove the recording?", parent=self):
            return
        self._closing.set()
        if self.recorder:
            self.recorder.stop()
            self.record_file.unlink(missing_ok=True)
        self.destroy()


def run():
    Window().mainloop()

"""Operational network observations, separate from USB QC verdicts."""
import datetime
import json
import queue
import threading
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from network_qualification import NetworkObserver


def install_panel(tabs):
    panel = ttk.Frame(tabs, padding=10)
    tabs.add(panel, text="8  Network observations")
    ttk.Label(panel, text="Read-only network health evidence; no automatic qualification PASS.").pack(anchor="w")
    fields = {}
    for label, default in (("HTTPS origin", "https://localhost"), ("Binding UUID", ""),
                           ("ADMIN access token", ""), ("CA certificate file (optional)", "")):
        row = ttk.Frame(panel)
        row.pack(fill="x", pady=3)
        ttk.Label(row, text=label, width=32).pack(side="left")
        var = tk.StringVar(value=default)
        fields[label] = var
        ttk.Entry(row, textvariable=var, show="*" if "token" in label else "").pack(side="left", fill="x", expand=True)
    log = tk.Text(panel, height=15, state="disabled")
    events = queue.Queue()
    stop = threading.Event()
    worker = None

    def display(record):
        log.configure(state="normal")
        log.insert("end", json.dumps(record) + "\n")
        if int(log.index("end-1c").split(".")[0]) > 500:
            log.delete("1.0", "2.0")
        log.see("end")
        log.configure(state="disabled")

    def poll():
        while True:
            try:
                display(events.get_nowait())
            except queue.Empty:
                break
        panel.after(200, poll)

    def start():
        nonlocal worker
        if worker is not None and worker.is_alive():
            return
        origin, binding, token, ca = [v.get().strip() for v in fields.values()]
        if not binding or not token:
            messagebox.showerror("Network observations", "Binding UUID and ADMIN token required.")
            return
        path = filedialog.asksaveasfilename(defaultextension=".jsonl", filetypes=[("JSON lines", "*.jsonl")])
        if not path:
            return
        stop.clear()
        fields["ADMIN access token"].set("")

        def run():
            try:
                observer = NetworkObserver(origin, token, ca or None)
                with open(path, "x", encoding="utf-8") as output:
                    while not stop.is_set():
                        try:
                            record = observer.observe(binding)
                        except (OSError, ValueError) as exc:
                            record = {"observedAt": datetime.datetime.now(datetime.timezone.utc).isoformat(),
                                      "transport": "unknown", "error": type(exc).__name__}
                        output.write(json.dumps(record) + "\n")
                        output.flush()
                        events.put(record)
                        stop.wait(2)
            except Exception as exc:
                events.put({"error": type(exc).__name__, "status": "collection stopped"})
        worker = threading.Thread(target=run, daemon=True)
        worker.start()

    buttons = ttk.Frame(panel)
    buttons.pack(anchor="w", pady=8)
    ttk.Button(buttons, text="Start / save new evidence", command=start).pack(side="left")
    ttk.Button(buttons, text="Stop", command=stop.set).pack(side="left")
    ttk.Label(panel, text="Unplug Main Ethernet, isolate Main Wi-Fi, then remove BLE adapter. Restore in reverse.\nOld receivedAt values are stale evidence; compare timestamps. Do not infer sample delivery from health alone.").pack(anchor="w")
    log.pack(fill="both", expand=True)
    poll()

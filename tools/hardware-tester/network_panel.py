"""Operational network observations, separate from USB QC verdicts."""
import datetime
import json
import queue
import threading
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from network_qualification import NetworkObserver
from network_evidence import ACTIONS, NetworkEvidence


def install_panel(tabs):
    panel = ttk.Frame(tabs, padding=10)
    tabs.add(panel, text="8  Network observations")
    fields = {}
    for label, default in (("HTTPS origin", "https://localhost"), ("Username", ""),
                           ("Password", ""), ("CA certificate file (optional)", ""),
                           ("Assembly serial", ""), ("Operator", ""), ("Expected sensor codes (comma separated)", "")):
        row = ttk.Frame(panel)
        row.pack(fill="x", pady=3)
        ttk.Label(row, text=label, width=40).pack(side="left")
        var = tk.StringVar(value=default)
        fields[label] = var
        ttk.Entry(row, textvariable=var, show="*" if label == "Password" else "").pack(side="left", fill="x", expand=True)
    selection = ttk.Combobox(panel, state="readonly")
    selection.pack(fill="x")
    log = tk.Text(panel, height=15, state="disabled")
    events = queue.Queue()
    markers = queue.Queue()
    stop = threading.Event()
    worker = None
    observer = None
    controllers = []

    def display(record):
        log.configure(state="normal")
        log.insert("end", json.dumps(record) + "\n")
        if int(log.index("end-1c").split(".")[0]) > 500:
            log.delete("1.0", "2.0")
        log.see("end")
        log.configure(state="disabled")

    def poll():
        nonlocal observer, controllers
        while True:
            try:
                kind, value = events.get_nowait()
            except queue.Empty:
                break
            if kind == "connected":
                observer, controllers = value
                selection["values"] = [f"{x['site']} / {x['name']} / {x['id']}" for x in controllers]
                if controllers:
                    selection.current(0)
                display({"status": "connected", "controllers": len(controllers)})
            else:
                display(value)
        panel.after(200, poll)

    def busy():
        return worker is not None and worker.is_alive()

    def connect():
        nonlocal worker, observer, controllers
        if busy():
            return
        origin, username, password, ca = [fields[k].get() for k in ("HTTPS origin", "Username", "Password", "CA certificate file (optional)")]
        fields["Password"].set("")
        observer = None
        controllers = []
        selection.set("")
        selection["values"] = []
        def run():
            try:
                client = NetworkObserver(origin.strip(), "", ca.strip() or None)
                client.login(username.strip(), password)
                events.put(("connected", (client, client.controllers())))
            except Exception as exc:
                events.put(("record", {"status": "login/discovery failed", "error": type(exc).__name__}))
        worker = threading.Thread(target=run, daemon=True)
        worker.start()

    def start():
        nonlocal worker
        if busy():
            return
        index = selection.current()
        unit, operator = [fields[k].get().strip() for k in ("Assembly serial", "Operator")]
        if observer is None or not 0 <= index < len(controllers) or not unit or not operator:
            messagebox.showerror("Network observations", "Connect, select Main, and enter assembly serial and operator.")
            return
        codes = [code.strip() for code in fields["Expected sensor codes (comma separated)"].get().split(",")]
        try:
            evidence = NetworkEvidence(codes)
        except ValueError as exc:
            messagebox.showerror("Network observations", str(exc))
            return
        path = filedialog.asksaveasfilename(defaultextension=".jsonl", filetypes=[("JSON lines", "*.jsonl")])
        if not path:
            return
        controller = controllers[index].copy()
        binding = controller["id"]
        client = observer
        stop.clear()
        while not markers.empty():
            markers.get_nowait()
        def run():
            try:
                with open(path, "x", encoding="utf-8") as output:
                    def emit(record):
                        output.write(json.dumps(record) + "\n")
                        output.flush()
                        events.put(("record", record))

                    def save(record):
                        before = [(stage["action"], stage["status"]) for stage in evidence.stages]
                        evidence.record(record)
                        emit(record)
                        after = [(stage["action"], stage["status"]) for stage in evidence.stages]
                        if before != after:
                            for index, stage in enumerate(evidence.stages):
                                if index >= len(before) or before[index] != after[index]:
                                    emit({"kind": "stage_evidence", **stage})

                    save({"kind": "session", "unit": unit, "operator": operator, "binding": binding})
                    while not stop.is_set():
                        while not markers.empty():
                            save(markers.get_nowait())
                        try:
                            record = client.observe(binding)
                        except (OSError, ValueError) as exc:
                            record = {"observedAt": datetime.datetime.now(datetime.timezone.utc).isoformat(),
                                      "transport": "unknown", "error": type(exc).__name__}
                        save(record)
                        try:
                            readings = client.telemetry(controller["site"], controller["name"])
                            save({"kind": "latest_temperature_snapshot", "binding": binding,
                                  "observedAt": datetime.datetime.now(datetime.timezone.utc).isoformat(),
                                  "readings": readings})
                        except (OSError, ValueError, KeyError, TypeError) as exc:
                            save({"kind": "telemetry_error", "error": type(exc).__name__})
                        stop.wait(2)
                    while not markers.empty():
                        save(markers.get_nowait())
                    summary = evidence.summary()
                    save(summary)
                    save({"kind": "end", "observedAt": datetime.datetime.now(datetime.timezone.utc).isoformat()})
            except Exception as exc:
                events.put(("record", {"error": type(exc).__name__, "status": "collection stopped"}))
        worker = threading.Thread(target=run, daemon=True)
        worker.start()

    def mark(action):
        if busy() and not stop.is_set():
            markers.put({"kind": "operator_action", "action": action,
                         "observedAt": datetime.datetime.now(datetime.timezone.utc).isoformat()})

    buttons = ttk.Frame(panel)
    buttons.pack(anchor="w", pady=8)
    ttk.Button(buttons, text="Login / discover", command=connect).pack(side="left")
    ttk.Button(buttons, text="Start / save new evidence", command=start).pack(side="left")
    ttk.Button(buttons, text="Stop", command=stop.set).pack(side="left")
    row = ttk.Frame(panel)
    row.pack(anchor="w")
    actions = [name for name, _ in ACTIONS]
    actions.insert(3, "BLE removed")
    for action in actions:
        ttk.Button(row, text=action, command=lambda a=action: mark(a)).pack(side="left")
    ttk.Label(panel, text="Mark each action and wait for stage evidence before proceeding. Observed does not mean hardware PASS.").pack(anchor="w")
    log.pack(fill="both", expand=True)
    poll()

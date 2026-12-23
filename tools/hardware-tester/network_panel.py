"""Tk tab for unbound network test. No Client or credentials saved."""
import asyncio
import queue
import secrets
import socket
import sys
import threading
import tkinter as tk
from tkinter import ttk, messagebox, filedialog
from network_bench import Evidence, Receiver, private_ip, provision, ble_loop, STAGES, ACTIONS

class NetworkPanel:
    def __init__(self,parent,app):
        self.app=app; self.root=parent; self.events=queue.Queue(); self.stop=None; self.evidence=None; self.receiver=None; self.busy=False
        ttk.Label(parent,text="Standalone network bench • actual Direct sensors • no Client",style="Status.TLabel").pack(anchor="w")
        ttk.Label(parent,text="Requires pilot.15-netbench.1, an unbound Main, trusted RTC, mounted SD, and Windows BLE adapter.\nPC must remain connected by wired LAN to the test router. Use private test network, no port forwarding.",wraplength=1000).pack(anchor="w",pady=5)
        fields=ttk.Frame(parent); fields.pack(anchor="w")
        self.entries={}
        try:
            candidates=sorted({private_ip(x[4][0]) for x in socket.getaddrinfo(socket.gethostname(),None,socket.AF_INET) if x[4][0].startswith(("10.","172.","192.168."))})
        except Exception:
            candidates=[]
        for i,(key,label,default) in enumerate((("ip","PC wired LAN IPv4",""),("ssid","Test Wi-Fi SSID",""),("password","Wi-Fi password",""),("probes","Probe count","4"))):
            ttk.Label(fields,text=label).grid(row=i,column=0,sticky="w")
            v=tk.StringVar(value=(candidates[0] if key=="ip" and len(candidates)==1 else default)); self.entries[key]=v
            widget=ttk.Combobox(fields,textvariable=v,values=candidates,width=33) if key=="ip" else ttk.Entry(fields,textvariable=v,width=35,show="*" if key=="password" else "")
            widget.grid(row=i,column=1,sticky="w",padx=6,pady=2)
        ttk.Label(fields,text="COM: select in Test setup. USB used only for temporary setup.").grid(row=4,column=0,columnspan=2,sticky="w")
        controls=ttk.Frame(parent); controls.pack(anchor="w",pady=6)
        self.start_button=ttk.Button(controls,text="Start network bench",command=self.start); self.start_button.pack(side="left",padx=4)
        self.next_button=ttk.Button(controls,text="Begin next stage",command=self.next_stage); self.next_button.pack(side="left",padx=4)
        ttk.Button(controls,text="Stop",command=self.finish).pack(side="left",padx=4)
        ttk.Button(controls,text="Export network JSON evidence",command=self.export).pack(side="left",padx=4)
        self.status=tk.StringVar(value="Ready")
        self.instruction=tk.StringVar(value="Select COM and enter LAN details. Leave other tester runs stopped.")
        ttk.Label(parent,textvariable=self.status,style="Status.TLabel",wraplength=1000).pack(anchor="w")
        ttk.Label(parent,textvariable=self.instruction,wraplength=1000).pack(anchor="w",pady=5)
        self.table=ttk.Treeview(parent,columns=("path","sequence","bus","rom","value"),show="headings",height=7)
        for k,label,w in [("path","Received on",130),("sequence","Scan",80),("bus","Bus",80),("rom","Probe ROM",220),("value","Temperature °C",140)]:
            self.table.heading(k,text=label); self.table.column(k,width=w)
        self.table.pack(fill="both",expand=True)
        self.log=tk.StringVar(value="")
        ttk.Label(parent,textvariable=self.log,wraplength=1000).pack(anchor="w")
        parent.after(200,self.pump)

    def start(self):
        if self.busy or self.app.active or self.app.diag_running or self.app.flash_running:
            return messagebox.showwarning("Operation active","Stop other operations first.")
        try:
            a={k:v.get() for k,v in self.entries.items()}
            ip=private_ip(a["ip"])
            count=int(a["probes"])
            port=self.app.fields["port"].get()
            if not port or not 1<=count<=16: raise ValueError("Select COM and 1–16 sensors.")
            if not messagebox.askokcancel("Temporary network test","Use an isolated test LAN. Main must be unbound; no customer configuration is written. Keep Main continuously powered. If Windows asks, allow only private network access for this test."):
                return
        except Exception as e:
            return messagebox.showerror("Settings",str(e))
        self.entries["password"].set("")
        self.busy=True; self.stop=threading.Event(); self.evidence=None
        self.status.set("Starting temporary HTTPS receiver and configuring the Main...")
        self.table.delete(*self.table.get_children())
        def worker():
            token=secrets.token_hex(32)
            receiver=None
            try:
                evidence=Evidence(token,count,notify=lambda kind,data:self.events.put((kind,data)))
                receiver=Receiver(ip,evidence)
                self.receiver=receiver
                provision(port,ip,a["ssid"],a["password"],token,receiver.ca,evidence,self.stop)
                self.evidence=evidence
                self.events.put(("ready","Main configured. USB data is no longer used; do not remove USB power unless separately powered safely."))
                # WinRT requires MTA; Bleak initializes this worker, not Tk main thread.
                if sys.platform=="win32":
                    sys.coinit_flags=0
                asyncio.run(ble_loop(evidence,self.stop,lambda kind,data:self.events.put((kind,data))))
            except Exception as e:
                self.events.put(("error",str(e)))
            finally:
                if receiver: receiver.close()
                self.receiver=None
                self.events.put(("stopped","Network receiver stopped. Reset the board before a new test."))
        threading.Thread(target=worker,daemon=True).start()

    def next_stage(self):
        if not self.evidence or not self.busy: return
        with self.evidence.lock:
            j=self.evidence.stage_index+1
            if j>=len(STAGES): return messagebox.showinfo("Network bench","Export completed evidence.")
            if j and not self.evidence.stage_pass():
                return messagebox.showwarning("Current stage","Wait for three complete valid scans, or 60 seconds offline. If a step failed, stop and restart.")
        if not messagebox.askokcancel("Prepare step "+str(j+1),ACTIONS[j]+"\nClick OK immediately before performing this step."):
            return
        self.evidence.mark_stage()
        self.instruction.set(ACTIONS[j])

    def finish(self):
        if self.stop: self.stop.set()
        self.instruction.set("When receiver stops, reset Main. Restore previous operating firmware after testing.")

    def export(self):
        if not self.evidence:return messagebox.showwarning("No evidence","Start a real network bench first.")
        file=filedialog.asksaveasfilename(defaultextension=".json",filetypes=[("JSON evidence","*.json")])
        if file:
            self.evidence.export(file)
            messagebox.showinfo("Export","Evidence saved. This is not Client qualification.")

    def pump(self):
        while True:
            try: kind,data=self.events.get_nowait()
            except queue.Empty: break
            if kind=="sample":
                payload=data["payload"]
                for p in payload["probes"]:
                    key=p["rom"]
                    values=(data["path"],payload["sequence"],p["bus"],key,f'{p["value"]:.3f}')
                    if self.table.exists(key):self.table.item(key,values=values)
                    else:self.table.insert("","end",iid=key,values=values)
            elif kind=="ready": self.instruction.set(data+" Begin stage 1.")
            elif kind=="stopped": self.busy=False; self.log.set(data)
            elif kind=="error": self.log.set(data); messagebox.showerror("Network bench",data)
            else:self.log.set(data)
        if self.evidence and self.busy:self.status.set(self.evidence.status())
        self.start_button.configure(state="disabled" if self.busy else "normal")
        self.next_button.configure(state="normal" if self.busy and self.evidence else "disabled")
        self.root.after(200,self.pump)


"""Unbound Direct-16 network bench: actual TLS/GATT messages, volatile credentials."""
import asyncio
import base64
from datetime import datetime, timezone, timedelta
import hashlib
import ipaddress
import json
import math
import os
from pathlib import Path
import queue
import re
import secrets
import socket
import ssl
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, HTTPServer

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import rsa
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.x509.oid import NameOID

BINDING = "bioems-network-bench"
SERVICE = "4b494f45-4d53-4000-8000-000000000001"
TX = SERVICE[:-1] + "2"
RX = SERVICE[:-1] + "3"
PORT = 8443
PATH = "/api/v1/controller-runtime/exchange"
MAX_FRAME = 4096
STAGES = ("ethernet", "wifi", "bluetooth", "offline", "bluetooth", "wifi", "ethernet")
ACTIONS = (
    "Connect W5500 and 2.4 GHz Wi-Fi. Keep both available.",
    "Unplug RJ45 from Main; leave the wireless access point on.",
    "Disable only the ESP32's test Wi-Fi access point; keep PC Bluetooth on.",
    "Disable PC Bluetooth; keep Main and SD powered for >=60 seconds.",
    "Enable PC Bluetooth only; keep Wi-Fi and Ethernet unavailable.",
    "Restore test Wi-Fi; keep Ethernet disconnected.",
    "Reconnect Main RJ45; keep Wi-Fi and Bluetooth available.",
)
def private_ip(value):
    ip = ipaddress.IPv4Address(value)
    if not any(ip in ipaddress.IPv4Network(net) for net in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")):
        raise ValueError("Enter the PC's private LAN IPv4 address, not localhost or a public IP.")
    return str(ip)

def make_certificate(ip, folder):
    # Dedicated temporary CA and leaf; never install into Windows trust store.
    key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
    ca_key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
    now = datetime.now(timezone.utc)
    ca_name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "BIOEMS Bench " + secrets.token_hex(6))])
    ca = (x509.CertificateBuilder().subject_name(ca_name).issuer_name(ca_name)
          .public_key(ca_key.public_key()).serial_number(x509.random_serial_number())
          .not_valid_before(now-timedelta(days=1)).not_valid_after(now+timedelta(days=1))
          .add_extension(x509.BasicConstraints(ca=True, path_length=0), critical=True)
          .add_extension(x509.KeyUsage(False, False, False, False, False, True, True, False, False), critical=True)
          .sign(ca_key, hashes.SHA256()))
    leaf_name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, ip)])
    leaf = (x509.CertificateBuilder().subject_name(leaf_name).issuer_name(ca_name)
            .public_key(key.public_key()).serial_number(x509.random_serial_number())
            .not_valid_before(now-timedelta(days=1)).not_valid_after(now+timedelta(days=1))
            .add_extension(x509.BasicConstraints(ca=False, path_length=None), critical=True)
            .add_extension(x509.SubjectAlternativeName([x509.IPAddress(ipaddress.IPv4Address(ip))]), critical=False)
            .sign(ca_key, hashes.SHA256()))
    cert, pemkey = Path(folder)/"cert.pem", Path(folder)/"key.pem"
    cert.write_bytes(leaf.public_bytes(serialization.Encoding.PEM))
    pemkey.write_bytes(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    context.load_cert_chain(cert, pemkey)
    pemkey.unlink()
    cert.unlink()
    return context, ca.public_bytes(serialization.Encoding.PEM)

def seal(key, value):
    nonce = os.urandom(12)
    cipher = AESGCM(key).encrypt(nonce, json.dumps(value,separators=(",",":")).encode(), BINDING.encode())
    return json.dumps(dict(binding=BINDING, nonce=nonce.hex(), data=cipher[:-16].hex(), tag=cipher[-16:].hex()), separators=(",",":")).encode()

def open_frame(key, raw):
    if not 0 < len(raw) < MAX_FRAME:
        raise ValueError("invalid frame length")
    o = json.loads(raw)
    if not isinstance(o, dict) or set(o) != {"binding","nonce","data","tag"} or o["binding"] != BINDING:
        raise ValueError("not a bench envelope")
    if not all(isinstance(o[k],str) and re.fullmatch(r"[0-9a-f]+",o[k]) for k in ("nonce","data","tag")):
        raise ValueError("invalid envelope encoding")
    if len(o["nonce"]) != 24 or len(o["tag"]) != 32 or len(o["data"]) > 3072 or len(o["data"])%2:
        raise ValueError("invalid envelope size")
    return json.loads(AESGCM(key).decrypt(bytes.fromhex(o["nonce"]), bytes.fromhex(o["data"]+o["tag"]), BINDING.encode()))

class Evidence:
    def __init__(self, token, count, uid=None, notify=lambda *_: None):
        if not 1 <= count <= 16: raise ValueError("1–16 probes")
        self.key = hashlib.sha256(token.encode()).digest()
        self.count, self.uid, self.notify = count, uid, notify
        self.lock = threading.RLock()
        self.rows, self.ids, self.samples, self.stage_records = [], set(), {}, []
        self.by_id, self.confirmed, self.complete_groups = {}, set(), {}
        self.last_stage_traffic = 0.0
        self.stage_started, self.stage_index, self.stage_seen = None, -1, set()
        self.stage_invalid = False
        self.last_seq, self.last_received = 0, None
        self.inventory = None
    def mark_stage(self):
        with self.lock:
            if self.stage_index >= 0 and not self.stage_pass():
                raise ValueError("Current stage has not passed; do not skip it.")
            if self.stage_index >= len(STAGES)-1:
                raise ValueError("All stages observed. Export evidence.")
            if self.stage_index>=0:
                self.stage_records[-1].update(result="OBSERVED", confirmedScans=sorted(self.stage_seen), elapsedSeconds=round(time.monotonic()-self.stage_started,3))
            self.stage_index += 1
            self.stage_started = time.monotonic()
            self.last_stage_traffic = self.stage_started
            self.stage_seen = set()
            self.stage_invalid = False
            self.stage_records.append({"index":self.stage_index, "target":STAGES[self.stage_index], "startedUtc":datetime.now(timezone.utc).isoformat()})
    def stage_pass(self):
        if self.stage_index < 0 or self.stage_invalid: return False
        if STAGES[self.stage_index] == "offline":
            return time.monotonic()-max(self.last_stage_traffic,self.stage_started) >= 60 and not self.stage_seen
        return len(self.stage_seen) >= 3
    def status(self):
        with self.lock:
            if self.stage_index < 0: return "Waiting for operator to start stage 1"
            target = STAGES[self.stage_index]
            elapsed = time.monotonic()-self.stage_started
            return f"Stage {self.stage_index+1}/7: {target} | {len(self.stage_seen)} complete scans | {elapsed:.0f}s | "+("PASS evidence" if self.stage_pass() else "WAIT / NOT PASSED")
    def accept(self, raw, ingress, peer):
        msg = open_frame(self.key, raw)
        if not isinstance(msg,dict) or msg.get("type") != "bench-sample": raise ValueError("wrong type")
        rid, path, payload = msg.get("id"), msg.get("path"), msg.get("payload")
        if not isinstance(rid,str) or not re.fullmatch(r"[0-9a-f]{32}", rid): raise ValueError("bad message id")
        if ingress == "ble":
            if path != "bluetooth" or "sourceIp" in msg: raise ValueError("BLE path mismatch")
        elif ingress == "tls":
            if path not in ("ethernet","wifi") or msg.get("sourceIp") != peer: raise ValueError("TLS source mismatch")
        else: raise ValueError("unknown ingress")
        if not isinstance(payload,dict): raise ValueError("bad payload")
        seq, group, probes = (payload.get(k) for k in ("sequence","group","probes"))
        uid = payload.get("hardwareUid")
        previous = payload.get("previousAck")
        if not isinstance(previous,str) or (previous and not re.fullmatch(r"[0-9a-f]{32}",previous)):
            raise ValueError("invalid prior acknowledgement")
        if not isinstance(uid,str) or not re.fullmatch(r"[0-9a-fA-F]{12,32}",uid):
            raise ValueError("invalid board identity")
        if (type(seq) is not int or seq <= 0 or type(group) is not int or group not in range((self.count+3)//4)
            or payload.get("totalProbes") != self.count or not isinstance(probes,list)
            or len(probes) != min(4,self.count-group*4)):
            raise ValueError("wrong probe population or sequence")
        identities = set()
        for p in probes:
            if not isinstance(p,dict) or type(p.get("bus")) is not int or not 1<=p["bus"]<=8 or not isinstance(p.get("rom"),str) or not re.fullmatch(r"28[0-9A-F]{14}",p["rom"]):
                raise ValueError("bad probe identity")
            ident = (p["bus"],p["rom"])
            if ident in identities or p.get("status") != 0 or type(p.get("value")) not in (float,int) or not math.isfinite(p["value"]) or not -55 <= p["value"] <= 125:
                raise ValueError("invalid probe or value")
            identities.add(ident)
        if type(payload.get("utc")) is not int or payload["utc"] < 1760000000:
            raise ValueError("untrusted RTC")
        with self.lock:
            if self.uid is None or self.uid.lower() != uid.lower(): raise ValueError("wrong board")
            if rid in self.ids:
                # Replay is not counted and cannot advance a stage.
                raise ValueError("repeated message ID")
            if seq < self.last_seq or seq > self.last_seq+10000:
                raise ValueError("stale or unreasonable sequence")
            self.last_seq = max(self.last_seq,seq)
            phase = (seq,path)
            groups = self.samples.setdefault(phase,{})
            if group in groups: raise ValueError("duplicate scan group")
            if identities.intersection(set().union(*groups.values())): raise ValueError("duplicate probe in scan")
            groups[group] = identities
            self.ids.add(rid)
            now = time.monotonic()
            row = dict(receivedUtc=datetime.now(timezone.utc).isoformat(), id=rid, path=path, ingress=ingress, peer=peer, payload=payload, stage=self.stage_index)
            self.rows.append(row)
            self.by_id[rid] = row
            # A later authenticated frame names the last ACK that the ESP32
            # actually decrypted and accepted. Receiving/sending alone does not count.
            if previous in self.by_id:
                prior = self.by_id[previous]
                prior["controllerConfirmed"] = True
                self.confirmed.add(previous)
                prev_payload = prior["payload"]
                prev_key = (prior["stage"], prior["path"], prev_payload["sequence"])
                self.complete_groups.setdefault(prev_key,set()).add(prev_payload["group"])
                if (prior["stage"] == self.stage_index >= 0 and prior["path"] == STAGES[self.stage_index]
                    and len(self.complete_groups[prev_key]) == (self.count+3)//4):
                    self.stage_seen.add(prev_payload["sequence"])
            if self.stage_index >= 0 and STAGES[self.stage_index] == "offline":
                self.last_stage_traffic = now
                if now-self.stage_started > 15: self.stage_invalid = True
            if len(groups) == (self.count+3)//4:
                inventory = set().union(*groups.values())
                if self.inventory is None: self.inventory = inventory
                if self.inventory != inventory:
                    self.stage_invalid = True
                elif self.stage_index >= 0:
                    target = STAGES[self.stage_index]
                    if target != path and target != "offline" and now-self.stage_started > 45:
                        self.stage_invalid = True
                self.last_received = now
            self.samples = {k:v for k,v in self.samples.items() if k[0] >= self.last_seq-2}
        self.notify("sample", row)
        return seal(self.key, {"id":rid,"accepted":True})
    def export(self, file):
        with self.lock:
            complete = self.stage_index == len(STAGES)-1 and self.stage_pass()
            stages = [dict(r) for r in self.stage_records]
            if stages: stages[-1].update(result="OBSERVED" if self.stage_pass() else "INCOMPLETE",confirmedScans=sorted(self.stage_seen),elapsedSeconds=round(time.monotonic()-self.stage_started,3))
            data = dict(scope="standalone network bench, NOT production qualification", hardwareUid=self.uid, expectedProbes=self.count, stages=stages, currentStage=self.stage_index, outcome="BENCH_OBSERVED" if complete else "INCOMPLETE", readings=self.rows)
            Path(file).write_text(json.dumps(data,indent=2),encoding="utf-8")

class Receiver:
    def __init__(self, ip, evidence):
        self.folder = tempfile.TemporaryDirectory(prefix="bioems-netbench-")
        self.context, self.ca = make_certificate(ip, self.folder.name)
        class Handler(BaseHTTPRequestHandler):
            def setup(self):
                self.request.settimeout(5)
                super().setup()
            def log_message(self, *args): pass
            def do_POST(self):
                try:
                    n = int(self.headers.get("Content-Length","0"))
                    if self.path != PATH or not 0 < n < MAX_FRAME: raise ValueError()
                    blob = evidence.accept(self.rfile.read(n),"tls",self.client_address[0])
                    self.send_response(200); self.send_header("Content-Type","application/json")
                    self.send_header("Content-Length",str(len(blob))); self.end_headers(); self.wfile.write(blob)
                except Exception:
                    # Never print ciphertext, credentials or client data.
                    self.send_error(400,"Bench frame rejected")
        self.http = HTTPServer((ip,PORT),Handler)
        # Wrap per accepted socket rather than delaying the listening socket.
        self.http.socket = self.context.wrap_socket(self.http.socket,server_side=True,do_handshake_on_connect=False)
        self.thread = threading.Thread(target=self.http.serve_forever,daemon=True)
        self.thread.start()
    def close(self):
        self.http.shutdown(); self.http.server_close(); self.folder.cleanup()

async def ble_loop(evidence, stop, notify):
    from bleak import BleakScanner, BleakClient
    while not stop.is_set():
        try:
            devices = await BleakScanner.discover(timeout=4, service_uuids=[SERVICE])
            if len(devices) != 1:
                notify("status", "BLE: waiting for exactly one BIOEMS Main (found %d)"%len(devices))
                await asyncio.sleep(2); continue
            async with BleakClient(devices[0], timeout=10) as client:
                frames, buf = asyncio.Queue(maxsize=2), bytearray()
                def on_data(_, data):
                    buf.extend(data)
                    if len(buf) >= MAX_FRAME:
                        buf.clear(); return
                    while b"\n" in buf:
                        at=buf.index(b"\n")
                        try: frames.put_nowait(bytes(buf[:at]))
                        except asyncio.QueueFull: pass
                        del buf[:at+1]
                await client.start_notify(TX,on_data)
                notify("status","BLE subscribed, waiting for authenticated data")
                while client.is_connected and not stop.is_set():
                    try: frame=await asyncio.wait_for(frames.get(),timeout=1)
                    except asyncio.TimeoutError: continue
                    try: response=evidence.accept(frame,"ble",devices[0].address)+b"\n"
                    except Exception: continue
                    for offset in range(0,len(response),20):
                        await client.write_gatt_char(RX,response[offset:offset+20],response=True)
        except Exception:
            notify("status","BLE connection unavailable; retrying")
        await asyncio.sleep(2)

def provision(port, ip, ssid, password, token, ca, evidence, stop):
    import serial
    from integrated import read_main_identity
    from base64 import b64encode
    def enc(data): return b64encode(data).decode("ascii")
    if not 1 <= len(ssid.encode()) <= 32 or not 8<=len(password.encode())<=63:
        raise ValueError("Enter WPA2 2.4 GHz SSID and 8–63 byte password.")
    with serial.Serial(port,115200,timeout=.3,write_timeout=3) as com:
        time.sleep(3)
        uid,_=read_main_identity(com,stop)
        evidence.uid=uid
        def command(line, marker):
            if stop.is_set(): raise RuntimeError("Stopped")
            com.reset_input_buffer()
            com.write((line+"\n").encode("ascii"))
            deadline=time.monotonic()+8
            data=bytearray()
            while time.monotonic()<deadline and not stop.is_set():
                data.extend(com.read_until(b"\n",size=4096))
                if marker.encode() in data: return
                if b"NET_BENCH_COMMAND_REJECTED" in data: break
                if len(data)>32768: break
            raise RuntimeError("Main rejected or did not answer the bench command. Verify firmware, RTC, SD and unbound status; reset and retry.")
        command("netbenchinfo","NET_BENCH_BUILD:pilot.15-netbench.1")
        command("netbenchclear","NET_BENCH_COMMAND_OK")
        encoded=enc(ca)
        for i in range(0,len(encoded),160):
            command("netbenchca "+encoded[i:i+160],"NET_BENCH_COMMAND_OK")
        command("netbenchwifi "+enc(ssid.encode())+" "+enc(password.encode()),"NET_BENCH_COMMAND_OK")
        command("netbenchstart "+ip+" "+token,"NET_BENCH_COMMAND_OK")

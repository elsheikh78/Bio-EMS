import hashlib
import json
import ssl
import tempfile
import unittest
import urllib.request
from pathlib import Path
from unittest.mock import patch

from network_bench import BINDING, Evidence, Receiver, open_frame, private_ip, seal

TOKEN="a"*64
UID="010203040506"
KEY=hashlib.sha256(TOKEN.encode()).digest()

def frame(seq,path="ethernet",previous="",source="192.168.1.8",uid=UID,value=21.5):
    msg=dict(id=f"{seq:032x}",type="bench-sample",path=path,payload=dict(
      hardwareUid=uid,sequence=seq,group=0,totalProbes=1,utc=1798000000,previousAck=previous,
      probes=[dict(bus=1,rom="2801020304050607",status=0,value=value)]))
    if path!="bluetooth":msg["sourceIp"]=source
    return seal(KEY,msg)

class TestNetworkBench(unittest.TestCase):
    def setUp(self):
        self.ev=Evidence(TOKEN,1,UID)
    def accepted(self,seq,path="ethernet",previous=""):
        return open_frame(KEY,self.ev.accept(frame(seq,path,previous),"ble" if path=="bluetooth" else "tls","192.168.1.8"))
    def test_authenticated_confirmations_only(self):
        self.ev.mark_stage()
        for seq in range(1,4):
            self.assertTrue(self.accepted(seq)["accepted"])
        self.assertFalse(self.ev.stage_pass())
        for seq in range(4,7):
            self.accepted(seq,previous=f"{seq-3:032x}")
        self.assertTrue(self.ev.stage_pass())
        self.ev.mark_stage()
        self.assertFalse(self.ev.stage_pass())
    def test_wrong_path_wrong_uid_duplicate_and_cipher(self):
        with self.assertRaises(ValueError):self.ev.accept(frame(1),"ble","192.168.1.8")
        with self.assertRaises(ValueError):self.ev.accept(frame(1),"tls","192.168.1.9")
        with self.assertRaises(ValueError):self.ev.accept(frame(1,uid="000000000000"),"tls","192.168.1.8")
        with self.assertRaises(ValueError):self.ev.accept(frame(1,value=400),"tls","192.168.1.8")
        self.accepted(1)
        with self.assertRaises(ValueError):self.accepted(1)
        with self.assertRaises(Exception):self.ev.accept(seal(b"\0"*32,{"id":"bad"}),"tls","192.168.1.8")
        self.assertEqual(len(self.ev.rows),1)
    def test_offline_no_data_requires_sixty_seconds(self):
        self.ev.stage_index=3; self.ev.stage_started=100; self.ev.last_stage_traffic=100
        with patch("network_bench.time.monotonic",return_value=159):self.assertFalse(self.ev.stage_pass())
        with patch("network_bench.time.monotonic",return_value=160):self.assertTrue(self.ev.stage_pass())
        self.ev.stage_invalid=True
        with patch("network_bench.time.monotonic",return_value=200):self.assertFalse(self.ev.stage_pass())
    def test_ble_and_tls_ingress(self):
        self.assertTrue(self.accepted(1,"bluetooth")["accepted"])
        r=Receiver("127.0.0.1",self.ev)
        try:
            ctx=ssl.create_default_context(cadata=r.ca.decode())
            req=urllib.request.Request("https://127.0.0.1:8443/api/v1/controller-runtime/exchange",data=frame(2,source="127.0.0.1"),method="POST")
            with urllib.request.urlopen(req,context=ctx,timeout=3) as result:
                self.assertEqual(result.status,200)
                self.assertTrue(open_frame(KEY,result.read())["accepted"])
        finally:r.close()
    def test_no_public_network(self):
        self.assertEqual(private_ip("192.168.1.5"),"192.168.1.5")
        for ip in ["127.0.0.1","8.8.8.8","169.254.1.1"]:
            with self.assertRaises(ValueError):private_ip(ip)

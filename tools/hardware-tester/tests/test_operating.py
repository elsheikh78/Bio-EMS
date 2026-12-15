import hashlib,json,sys,tempfile,unittest
from pathlib import Path
from unittest.mock import patch,MagicMock
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import operating

class OperatingTests(unittest.TestCase):
 def setUp(self):
  self.tmp=tempfile.TemporaryDirectory();self.addCleanup(self.tmp.cleanup);self.root=Path(self.tmp.name)
  def entry(path,data=b'fixture'):
   p=self.root/path;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(data)
   return {'path':path,'sha256':hashlib.sha256(data).hexdigest()}
  self.entry=entry
  self.m={'schema':1,'purpose':'integrated-operating-firmware','source_commit':'a'*40,
          'main_firmware_reproducible':True,'targets':{},
          'tools':{k:entry('runtime/'+k) for k in ['esptool']}}
  self.m['targets']['esp32s3']={'board':'esp32s3','firmware':'0.1.0-pilot.15','flash':{'mode':'dio','frequency':'80m','size':'4MB'},
    'images':[dict(entry('firmware/main'+str(i)),offset=o) for i,o in enumerate(['0x0','0x8000','0x10000'])]}
  main_segments=[{'offset':entry['offset'],'file':'main'+str(i),'sha256':entry['sha256']}
                 for i,entry in enumerate(self.m['targets']['esp32s3']['images'])]
  main_manifest={'target':'esp32s3','firmwareVersion':'0.1.0-pilot.15','sourceCommit':'a'*40,
                 'reproducibleBuild':True,'segments':main_segments}
  manifest_path=self.root/'firmware/main-manifest.json';manifest_path.parent.mkdir(parents=True,exist_ok=True)
  manifest_path.write_text(json.dumps(main_manifest))
  self.m['main_firmware_manifest']={'path':'firmware/main-manifest.json','sha256':hashlib.sha256(manifest_path.read_bytes()).hexdigest()}
  self.save()
 def save(self):(self.root/'firmware/operating-manifest.json').write_text(json.dumps(self.m))
 def sync_main_manifest(self):
  path=self.root/'firmware/main-manifest.json'
  manifest=json.loads(path.read_text())
  images=self.m['targets']['esp32s3']['images']
  for segment,image in zip(manifest['segments'],images):
   segment['offset']=image['offset'];segment['sha256']=image['sha256']
  path.write_text(json.dumps(manifest))
  self.m['main_firmware_manifest']['sha256']=hashlib.sha256(path.read_bytes()).hexdigest()
  self.save()
 def test_write_targets_never_erase_nvs_or_disable_verification(self):
  for target in operating.TARGETS.values():
   cmd,_,_=operating.command(self.root,target,'COM7')
   for unsafe in ['erase_flash','--force','-F','-V','0x9000','0xe000']:self.assertNotIn(unsafe,cmd)
   self.assertIn('write_flash',cmd)
 def test_detect_never_writes(self):
  for target in operating.TARGETS.values():
   cmd,_,_=operating.command(self.root,target,'COM1',True);self.assertNotIn('write_flash',cmd);self.assertNotIn('-U',cmd)
 def test_bad_package_blocks_process_and_retains_failure(self):
  (self.root/'firmware/main0').write_bytes(b'corrupt')
  with patch('operating.run_command') as run:
   r,p=operating.perform(self.root,'esp32s3','COM1','unit','op',self.root/'events',lambda s:None)
  run.assert_not_called();self.assertFalse(r['success']);self.assertEqual(json.loads(p.read_text()),r)
 def test_missing_runtime_is_failure(self):
  with patch('operating.run_command'),patch('operating.verify_runtime',side_effect=RuntimeError('no runtime')):
   r,_=operating.perform(self.root,'esp32s3','COM1','u','o',self.root/'events',lambda s:None)
  self.assertFalse(r['success']);self.assertIn('no runtime',r['error'])
 def test_success_keeps_hashes_and_identity(self):
  with patch('operating.run_command'),patch('operating.verify_runtime',return_value={'board':'esp32s3','firmware':'0.1.0-pilot.15'}):
   r,_=operating.perform(self.root,'esp32s3','COM1','u','o',self.root/'events',lambda s:None)
  self.assertTrue(r['success']);self.assertEqual(r['firmware'],'0.1.0-pilot.15');self.assertEqual(r['source_commit'],'a'*40);self.assertIn('sha256',r['images'][0])
 def test_detect_does_not_claim_runtime(self):
  with patch('operating.run_command'),patch('operating.verify_runtime') as verify:
   r,_=operating.perform(self.root,'esp32s3','COM1','u','o',self.root/'events',lambda s:None,True)
  verify.assert_not_called();self.assertNotIn('runtime',r);self.assertTrue(r['success'])
 def test_reject_missing_reproducible_build_provenance(self):
  self.m['main_firmware_reproducible']=False;self.save()
  with self.assertRaisesRegex(ValueError,'provenance'):operating.load_target(self.root,'esp32s3')
 def test_reject_original_manifest_image_mismatch(self):
  path=self.root/'firmware/main-manifest.json';manifest=json.loads(path.read_text())
  manifest['segments'][0]['sha256']='c'*64;path.write_text(json.dumps(manifest))
  self.m['main_firmware_manifest']['sha256']=hashlib.sha256(path.read_bytes()).hexdigest();self.save()
  with self.assertRaisesRegex(ValueError,'differ'):operating.load_target(self.root,'esp32s3')
 def test_reject_layout_nvs_wrong_version_and_baud(self):
  self.m['targets']['esp32s3']['images'][1]['offset']='0x9000';self.sync_main_manifest()
  with self.assertRaisesRegex(ValueError,'layout'):operating.load_target(self.root,'esp32s3')
  self.m['targets']['esp32s3']['firmware']='qc-sensors-0.1.0';self.save()
  with self.assertRaisesRegex(ValueError,'version'):operating.load_target(self.root,'esp32s3')
 def test_reject_traversal_and_bad_port(self):
  self.m['targets']['esp32s3']['images'][0]['path']='../escape';self.save()
  with self.assertRaises(ValueError):operating.command(self.root,'esp32s3','COM1')
  with self.assertRaisesRegex(ValueError,'COM'):operating.command(self.root,'esp32s3','--erase')
 def test_tool_corruption(self):
  (self.root/'runtime/esptool').write_bytes(b'bad')
  with self.assertRaisesRegex(ValueError,'checksum'):operating.command(self.root,'esp32s3','COM1')
 def test_reject_oversize_partition_image(self):
  self.m['targets']['esp32s3']['images'][1]=dict(self.entry('firmware/huge',b'x'*4097),offset='0x8000');self.sync_main_manifest()
  with self.assertRaisesRegex(ValueError,'protected'):operating.load_target(self.root,'esp32s3')
 def test_main_runtime_uses_status_not_provisioning(self):
  serial=MagicMock()
  with patch.dict(sys.modules,{'serial':serial}),patch('operating.time.sleep'),patch('integrated.exchange',return_value='status') as exchange,patch('integrated.identify',return_value=('a'*12,'0.1.0-pilot.15')):
   r=operating.verify_runtime('COM3','esp32s3')
  self.assertEqual(r['firmware'],'0.1.0-pilot.15');self.assertEqual(exchange.call_args.args[1],'status')

class OperatingPackageTests(unittest.TestCase):
 setUp=OperatingTests.setUp
 save=OperatingTests.save
 def package_fixture(self):
  source=self.root/'governed-main';source.mkdir()
  segments=[]
  for i,offset in enumerate(['0x0','0x8000','0x10000']):
   p=source/('image'+str(i)+'.bin');p.write_bytes(b'main fixture')
   segments.append({'offset':offset,'file':p.name,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()})
  manifest={'target':'esp32s3','firmwareVersion':'0.1.0-pilot.15','sourceCommit':'a'*40,
            'reproducibleBuild':True,'segments':segments,'flash':{'mode':'dio','frequency':'80m','size':'4MB'}}
  (source/'manifest.json').write_text(json.dumps(manifest))
  (self.root/'firmware/qc-manifest.json').write_text(json.dumps({'tools':self.m['tools'],'tool_files':[]}))
  return source
 def test_package_requires_same_source_and_only_esp32s3(self):
  from build_operating_package import build
  source=self.package_fixture();m=build(source,'a'*40,self.root)
  for t in operating.TARGETS.values():operating.command(self.root,t,'COM9')
  self.assertEqual(set(m['targets']),{'esp32s3'})
  with self.assertRaisesRegex(ValueError,'exact source'):build(source,'b'*40,self.root)
 def test_package_rejects_non_reproducible_main(self):
  from build_operating_package import build
  source=self.package_fixture();manifest=json.loads((source/'manifest.json').read_text())
  manifest['reproducibleBuild']=False;(source/'manifest.json').write_text(json.dumps(manifest))
  with self.assertRaisesRegex(ValueError,'reproducible-build'):build(source,'a'*40,self.root)
 def test_package_rejects_main_corruption(self):
  from build_operating_package import build
  source=self.package_fixture();(source/'image0.bin').write_bytes(b'bad')
  with self.assertRaisesRegex(ValueError,'segment'):build(source,'a'*40,self.root)

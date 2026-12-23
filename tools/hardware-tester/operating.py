"""Offline operating firmware upload for integration; never provisions identity."""
import json
import re
import time
import uuid
from datetime import datetime, timezone
from pathlib import Path
from flashing import checked_file, run_command


MAIN_FIRMWARE = '0.1.0-pilot.15'
TARGETS = {'Main ESP32-S3 pilot.15':'esp32s3'}

def load_target(root, target):
    root=Path(root).resolve()
    m=json.loads((root/'firmware/operating-manifest.json').read_text(encoding='utf-8'))
    if m.get('schema')!=1 or m.get('purpose')!='integrated-operating-firmware':
        raise ValueError('Unsupported operating firmware package')
    if m.get('main_firmware_reproducible') is not True:
        raise ValueError('Main firmware provenance is missing reproducible-build evidence')
    manifest_entry=m.get('main_firmware_manifest')
    if not isinstance(manifest_entry,dict):
        raise ValueError('Original Main firmware manifest is missing')
    main_manifest_path=checked_file(root,manifest_entry)
    main_manifest=json.loads(main_manifest_path.read_text(encoding='utf-8'))
    if (main_manifest.get('target')!='esp32s3' or main_manifest.get('firmwareVersion')!=MAIN_FIRMWARE
        or main_manifest.get('sourceCommit')!=m.get('source_commit')
        or main_manifest.get('reproducibleBuild') is not True):
        raise ValueError('Original Main firmware manifest does not match reproducible pilot provenance')
    if target not in TARGETS.values() or not re.fullmatch('[0-9a-f]{40}',m.get('source_commit','')):
        raise ValueError('Invalid target or source commit')
    if set(m['targets']) != {'esp32s3'} or set(m['tools']) != {'esptool'}:
        raise ValueError('Operating package must be ESP32-S3 only')
    t=m['targets'][target]
    if t.get('board')!='esp32s3' or t.get('firmware')!=MAIN_FIRMWARE:
        raise ValueError('Wrong operating board or firmware version')
    images=[(entry,checked_file(root,entry)) for entry in t['images']]
    expected=[(segment.get('offset'),segment.get('sha256')) for segment in main_manifest.get('segments',[])]
    actual=[(entry.get('offset'),entry.get('sha256')) for entry,_ in images]
    if expected!=actual:
        raise ValueError('Operating Main images differ from the original governed firmware manifest')
    if [e.get('offset') for e,_ in images]!=['0x0','0x8000','0x10000']:
        raise ValueError('Unsupported operating flash layout; NVS writes are forbidden')
    for (_,path),limit in zip(images,(0x8000,0x1000,0x3f0000)):
        if not 0<path.stat().st_size<=limit:raise ValueError('Image overlaps protected region or exceeds flash')
    f=t['flash']
    if f.get('mode') not in ('dio','qio','dout','qout') or f.get('frequency') not in ('40m','80m') or f.get('size')!='4MB':
        raise ValueError('Unsupported Main flash settings')
    tools={k:checked_file(root,v) for k,v in m['tools'].items()}
    for entry in m.get('tool_files',[]):checked_file(root,entry)
    return m,t,images,tools

def command(root,target,port,detect=False):
    if not re.fullmatch(r'COM[1-9][0-9]*',port or '',re.I):raise ValueError('Select a Windows COM port')
    m,t,images,tools=load_target(root,target)
    cmd=[str(tools['esptool']),'--chip','esp32s3','--port',port,'--baud','115200']
    if detect:cmd+=['chip_id']
    else:
        f=t['flash'];cmd+=['write_flash','--flash_mode',f['mode'],'--flash_freq',f['frequency'],'--flash_size',f['size']]
        for entry,path in images:cmd += [entry['offset'],str(path)]
    return cmd,m,t

def verify_runtime(port,target):
    import serial
    import threading
    from integrated import read_main_identity
    if target != 'esp32s3':
        raise ValueError('Unsupported operating flash target')
    with serial.Serial(port,115200,timeout=.3,write_timeout=3) as stream:
        time.sleep(2);uid,firmware=read_main_identity(stream,threading.Event())
    return {'board':'esp32s3','uid':uid,'firmware':firmware,'verification':'Main console identity; no commissioning performed'}

def perform(root,target,port,unit,operator,evidence_dir,emit,detect=False):
    if not unit.strip() or not operator.strip():raise ValueError('Enter unit serial and operator')
    record={'id':str(uuid.uuid4()),'utc':datetime.now(timezone.utc).isoformat(), 'purpose':'integrated-operating-firmware',
            'target':target,'port':port,'unit':unit,'operator':operator,'operation':'detect' if detect else 'flash','success':False,'log':[]}
    destination=Path(evidence_dir);destination.mkdir(parents=True,exist_ok=True);path=destination/(record['id']+'.json')
    def log(line):record['log'].append(line);emit(line)
    try:
        cmd,m,t=command(root,target,port,detect)
        record.update(source_commit=m['source_commit'],firmware=t['firmware'],images=t['images'])
        log('Detecting operating target.' if detect else 'Writing operating firmware. Do not unplug. No credentials or binding are created.')
        run_command(cmd,log)
        if not detect:
            record['runtime']=verify_runtime(port,target)
            if record['runtime'].get('firmware')!=t['firmware']:
                raise ValueError('Live Main firmware differs from the operating image manifest')
        record['success']=True
        log('DETECTION OK; no write performed.' if detect else 'OPERATING UPLOAD AND RUNTIME VERIFIED. Hardware acceptance is a separate run.')
    except Exception as exc:record['error']=str(exc);log('FAILED: '+str(exc))
    finally:path.write_text(json.dumps(record,indent=2),encoding='utf-8')
    return record,path

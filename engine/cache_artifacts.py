"""Content-validated final-artifact cache; interrupted outputs are never activated."""
from pathlib import Path
import json,hashlib,os,time,shutil
from common import sha,write_json

def digest(value):return hashlib.sha256(json.dumps(value,sort_keys=True).encode()).hexdigest()

def valid(stamp,key,outputs):
 try:
  old=json.loads(Path(stamp).read_text())
  return old['format']==2 and old['key']==key and old['outputs']=={str(p):sha(p) for p in outputs}
 except (OSError,ValueError,KeyError):return False

def artifact(stamp,inputs,outputs,produce):
 outputs=list(map(Path,outputs))
 def without_outputs(value):
  value=json.loads(json.dumps(value))
  if isinstance(value.get('inputs'),dict):
   for p in outputs:value['inputs'].pop(str(p),None)
  return value
 inputs=without_outputs(inputs);key=digest(inputs)
 if valid(stamp,key,outputs):return {'reused':True,'key':key}
 # Repair only the demonstrated output-as-input bookkeeping defect. Actual input identities,
 # command/tool hashes AND every current output must match; no code or data is normalized.
 try:
  old=json.loads(Path(stamp).read_text())
  self_dependency=isinstance(old['inputs'].get('inputs'),dict) and any(str(p) in old['inputs']['inputs'] for p in outputs)
  if self_dependency and old['key']==digest(old['inputs']) and without_outputs(old['inputs'])==inputs and valid(stamp,old['key'],outputs):
   backup=Path(stamp).with_name(Path(stamp).name+'.before-output-fix-'+str(time.time_ns()));backup.write_text(json.dumps(old,indent=2),encoding='utf-8')
   write_json(stamp,{'format':2,'key':key,'inputs':inputs,'outputs':old['outputs'],'bookkeeping_repair_from':str(backup)})
   return {'reused':True,'key':key,'bookkeeping_repaired':True}
 except (OSError,ValueError,KeyError,TypeError):pass
 # Producer writes exclusive siblings. Existing complete outputs survive a producer failure.
 temps=[p.with_name(p.name+'.pending-'+str(time.time_ns())) for p in outputs]
 produce(temps)
 assert all(p.is_file() and p.stat().st_size for p in temps),'Missing/empty pending output'
 # Preserve replaced local cache artifacts for reproducibility. Copy first, then publish atomically.
 for q in outputs:
  if q.exists():shutil.copyfile(q,q.with_name(q.name+'.previous-'+str(time.time_ns())))
 for p,q in zip(temps,outputs):os.replace(p,q)
 write_json(stamp,{'format':2,'key':key,'inputs':inputs,'outputs':{str(p):sha(p) for p in outputs}})
 return {'reused':False,'key':key}

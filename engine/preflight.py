"""Local prerequisite audit. Never downloads or installs software."""
from pathlib import Path
import sys,shutil,subprocess,re,json
from common import compiler,sha,tool_env
def check(deps):
 if sys.version_info<(3,10):raise RuntimeError('Python 3.10+ required / Se requiere Python 3.10+')
 result={'python':sys.version,'python_executable':sys.executable}
 for tool,minimum in [('cmake',(3,22)),('ninja',(1,11))]:
  exe=shutil.which(tool)
  if not exe:raise RuntimeError('Missing prerequisite / Requisito ausente: '+tool)
  r=subprocess.run([exe,'--version'],capture_output=True,text=True,check=True)
  version=re.search(r'(\d+)\.(\d+)(?:\.(\d+))?',r.stdout)
  if not version or tuple(map(int,version.groups()[:2]))<minimum:raise RuntimeError('Unsupported version / Version no compatible: '+tool)
  result[tool]={'path':exe,'version':r.stdout.strip(),'sha256':sha(exe)}
 required=json.loads(Path(__file__).with_name('toolchain-required.json').read_text(encoding='utf-8'))
 if not compiler().is_file() or sha(compiler())!=required['clang_sha256']:raise RuntimeError('Exact Clang 23.1.4 revision required / Se requiere la revision exacta documentada de Clang 23.1.4')
 for rel,h in required['dependencies'].items():
  p=deps/rel
  if not p.is_file() or sha(p)!=h:raise RuntimeError('Missing or incompatible dependency / Dependencia ausente o incompatible: '+rel)
 env=tool_env()
 for key in ['VCToolsVersion','WindowsSDKVersion','VCINSTALLDIR','WindowsSdkDir']:
  if not env.get(key):raise RuntimeError('Missing C++ Build Tools/Windows SDK / Falta C++ Build Tools/Windows SDK: '+key)
  result[key]=env[key]
 result['clang']=subprocess.run([compiler(),'--version'],capture_output=True,text=True,check=True).stdout.strip()
 result['dependency_hashes']=required['dependencies'];return result

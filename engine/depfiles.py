"""Read clang Windows make depfiles without interpreting directory backslashes as shell escapes."""
from pathlib import Path
def parse_depfile(path,base):
 text=Path(path).read_text(encoding='utf-8').replace('\\\n',' ')
 assert ': ' in text,'Missing make target separator'
 text=text.split(': ',1)[1];words=[];part=[];i=0
 while i<len(text):
  c=text[i]
  if c=='\\' and i+1<len(text) and text[i+1] in ' \t#':part.append(text[i+1]);i+=2;continue
  if c=='$' and i+1<len(text) and text[i+1]=='$':part.append('$');i+=2;continue
  if c.isspace():
   if part:words.append(''.join(part));part=[]
  else:part.append(c)
  i+=1
 if part:words.append(''.join(part))
 result={}
 for token in words:
  p=Path(token)
  if not p.is_absolute():p=Path(base)/p
  p=p.resolve();assert p.is_file(),'Unresolved compiler dependency: '+str(p)
  import hashlib
  h=hashlib.sha256()
  with p.open('rb') as f:
   for block in iter(lambda:f.read(1<<20),b''):h.update(block)
  result[str(p)]=h.hexdigest()
 assert result,'Empty dependency list is invalid'
 return result

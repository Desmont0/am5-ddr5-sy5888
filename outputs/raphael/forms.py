from pathlib import Path
import re,struct
dump=Path(__file__).resolve().parents[2]/'work/bios17/fresh/test.cap.dump'
files=[]
for f in dump.rglob('body.bin'):
 if 'PE32 image section' not in f.parent.name or f.stat().st_size>5000000:continue
 b=f.read_bytes()
 if 'ABL Console Out Control'.encode('utf-16le') in b or 'ABL Version'.encode('utf-16le') in b:files.append(f)
for f in files:
 b=f.read_bytes()

 if f.parent.parent.name[:3] not in ('103','105','107','230'):continue
 start=b.find(b'en-US\0')-46
 i=start+52
 names={};idx=1
 while b[i]:
  typ=b[i];i+=1
  if typ==0x14:
   j=i
   while b[j:j+2]!=b'\0\0':j+=2
   names[idx]=b[i:j].decode('utf-16le',errors='replace');i=j+2;idx+=1
  elif typ==0x22:idx+=b[i];i+=1
  elif typ==0x21:idx+=int.from_bytes(b[i:i+2],'little');i+=2
  else:raise Exception(typ)
 start2=max(m.start()-3 for m in re.finditer(rb'\x02\x0e\xa7',b[:start]))
 def w(r,k):return int.from_bytes(r[k:k+2],'little')
 i=start2+4;stack=[];ops=[];forms={};refs=[]
 while i<start:
  op=b[i];n=b[i+1]&127
  if n<2:break
  r=b[i:i+n]
  if op==0x29:
   if stack: stack.pop()
  else:
   if op==1:forms[w(r,2)]=names.get(w(r,4))
   if op==15:refs.append((w(r,13),list(stack),i))
   ops.append((op,r,list(stack),i))
   if b[i+1]&128:stack.append((op,r,i))
  i+=n
 for o,r,st,loc in ops:
  if o==36:print(f.parent.parent.name,r[22:-1].decode(),w(r,20))
 if f.parent.parent.name[:3] not in ('103','230'):
  print('Serial selector:',any(o==5 and names.get(w(r,2))=='ABL Console Out Serial Port' for o,r,_,_ in ops))
  continue
 for dest,st,loc in refs:
  if dest in (0x7005,0x7007,0x7040):
   print(hex(loc),forms[dest], 'SuppressIf prefixes:',[b[j:j+4].hex() for o,x,j in st if o==10])
 for o,r,st,loc in ops:
  if o==5 and re.search('ABL Console|ESPI ABL|ABL PMU|ESPI Enable',names.get(w(r,2),''),re.I):
   print(hex(loc),names[w(r,2)],'Question',hex(w(r,6)),'VarOffset',hex(w(r,10)), [(names.get(w(x,2)),x[6]) for a,x,s,p in ops if a==9 and s and s[-1][-1]==loc])


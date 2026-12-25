"""Replay selected DXE and ABL instructions offline. No hardware access. Python + unicorn."""
import pathlib,struct,zlib,hashlib,re,uuid
from unicorn import *
from unicorn.x86_const import *
from unicorn.arm_const import *
root=pathlib.Path(__file__).resolve().parents[2]/'work/bios17/fresh'
cap=(root/'test.cap').read_bytes()
assert hashlib.sha256(cap).hexdigest()=='452927c3ea0d745bfe66b151f73b76ebcb4f695003255e1aa8e9d51fd63c727f'
def image(g):
 p,=(root/'test.cap.dump').glob('**/* '+g+'/*PE32 image section/body.bin')
 return p.read_bytes()
b=image('2848A12F-3F86-47C7-81D8-D3FD47B205B2')
assert b[0x9016:0x906f]==image('B8B6F485-E404-498A-9C6E-7279CADA1474')[0x392a:0x3983]
P={k:zlib.decompress(cap[0x197c00+v:]) for k,v in struct.iter_unpack('<II',cap[0x197c00:0x197c00+152])}
def dxe(buf,pcd=255):
 u=Uc(UC_ARCH_X86,UC_MODE_64);u.mem_map(0x100000,0x200000)
 base,S,T=0x100000,0x200000,0x210000
 u.mem_write(base,b)
 u.mem_write(S,bytes(buf))
 for r,v in [(UC_X86_REG_RCX,S),(UC_X86_REG_RDX,T),(UC_X86_REG_RSP,0x2ff008)]:u.reg_write(r,v)
 for off in [0x78,0xd8,0x90,0xa0,0xb0,0xc0,0x80,0x10]:
  u.mem_write(T+off,struct.pack('<Q',T+0x1000+off))
  u.mem_write(T+0x1000+off,b'\xc3')
 u.mem_write(base+0x5db8,b'\xc3')
 for a in [0x5d7c,0x5df4]:u.mem_write(base+a,b'\xc3')
 u.mem_write(T+8,struct.pack('<Q',T+0x1200));u.mem_write(T+0x1200,b'\xc3')
 out={}
 def hook(u,a,size,_):
  if a in (base+0x5db8,base+0x5d7c):u.reg_write(UC_X86_REG_RAX,T)
  elif a==base+0x5df4:u.reg_write(UC_X86_REG_RAX,pcd)
  elif T+0x1000<=a<=T+0x1200:
   off=a-T-0x1000
   if off in [0x90,0xa0,0xb0,0xc0]:
    key=u.reg_read(UC_X86_REG_R8)&0xffffffff
    out[key]=(u.reg_read(UC_X86_REG_RDX)&255,off,u.reg_read(UC_X86_REG_R9)&((1<<(8 if off<=0xa0 else 16 if off==0xb0 else 32))-1))
   u.reg_write(UC_X86_REG_RAX,pcd if off==0x10 else 0)
 u.hook_add(UC_HOOK_CODE,hook,begin=T+0x1000,end=T+0x1200)
 u.hook_add(UC_HOOK_CODE,hook,begin=base+0x5d7c,end=base+0x5df4)
 u.emu_start(base+0x7e08,base+0x9514,count=8000)
 assert u.reg_read(UC_X86_REG_RIP)==base+0x9514
 return out
from capstone import *
import csv,collections
from pathlib import Path
outdir=Path(__file__).parent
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

labels={w(x,10):names.get(w(x,2),'') for op,x,st,loc in ops if op in [5,6,7,0x1c] and len(x)>11}
print('labels',len(labels))
z=P[25]
arm=Cs(CS_ARCH_ARM,CS_MODE_THUMB);arm.detail=True
reads={}
for m in re.finditer(rb'\xd0\xf8[\xd0\xd4\xd8\xdc]\x20',z):
 a=m.start()
 i=next(i for i in arm.disasm(z[a+4:a+12],a+4) if '[pc,' in i.op_str)
 ptr=((i.address+4)&~3)+i.operands[1].mem.disp
 uid=struct.unpack_from('<I',z,ptr)[0]
 reads[uid]=(a,z[a+2])
x86=Cs(CS_ARCH_X86,CS_MODE_64)
ins=list(x86.disasm(b[0x7e08:0x9514],0x7e08))
keys={int(i.op_str[5:],16):i.address for i in ins if i.mnemonic=='mov' and i.op_str.startswith('r8d, 0x')}
pairs={}
keys_at=collections.defaultdict(list)
board={}
for i in ins:
 if i.address>=0x918a and i.mnemonic=='mov' and i.op_str.startswith('ebx, 0x'):current=i.op_str[5:]
 if i.mnemonic=='mov' and i.op_str.startswith('r8d, 0x'):
  k=int(i.op_str[5:],16);keys_at[k].append('%04X'%i.address)
  if i.address>=0x918a:board[k]=current
board.update({0x016da8ca:'service 4BA',0xe5325c7b:'0xaa002',0x419ff338:'0xaa003'})
pairs[0xb331378e]=(8,0xc0)
seen=set()
for v in [0,1,2,10,0x4b,255]:
 buf=bytearray([v]*2016)
 ref=dxe(buf)
 seen.update(ref)
 # Identify direct copies by changing exactly one source byte.
 for pos in sorted(set(int(x,16) for i in ins for x in re.findall(r'\[rbx \+ (0x[\da-f]+)\]',i.op_str))):
  buf[pos]=0x57
  res=dxe(buf)
  buf[pos]=v
  for k,(_,off,t) in res.items():
   if k in ref and ref[k][2]!=t and t&255==0x57:
    pairs[k]=(pos,off)
    seen.add(k)
buf=bytearray(2016);buf[0xb8]=1;buf[0x36c]=0x57
other=dxe(buf,1)
assert other[0xa7c33753][2]==0x57
pairs[0xa7c33753]=(0x36c,0xc0)
seen.update(other);seen.update(dxe(buf,0))
print('static',len(keys),'seen',len(seen),'direct',len(pairs),'19h',len(reads))
with (outdir/'map4016.csv').open('w',encoding='utf-8-sig',newline='') as h:
 wri=csv.writer(h); wri.writerow(['UID','DXE R8D','Setup','IFR','method','observed DXE','19h read','19h method','CAP token candidates','literal in ABL parts','platform service'])
 for uid in sorted(keys.keys()|reads.keys()|seen):
  a,off=pairs.get(uid,(None,None))
  val=struct.pack('<I',uid)
  fac=' '.join(f'{m.start():X}={struct.unpack_from("<I",cap,m.end())[0]:X}' for m in re.finditer(re.escape(val),cap) if m.start()>=0x380000 and m.start()<0x390000+0x2000)
  row=[f'{uid:08X}',('%04X'%keys[uid]) if uid in keys else '',f'{a:03X}' if a!=None else '',labels.get(a,''),f'{off:X}' if off else '',int(uid in seen),*(['%04X'%reads[uid][0],'%02X'%reads[uid][1]] if uid in reads else ['','']),fac,' '.join('%02X'%k for k,y in P.items() if val in y)]
  row[1]=' '.join(keys_at[uid])
  wri.writerow(row+[board.get(uid,'')])
  if uid in reads or re.search('PMIC|Training|Power Down|SPD Hub|Memory Context',row[3],re.I):print(*row[:9])

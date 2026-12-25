from unicorn import *
from unicorn.arm_const import *
from pathlib import Path
import zlib,struct,hashlib,itertools,csv
p=Path(__file__).resolve().parent
cap=(p/'../../work/bios17/fresh/test.cap').read_bytes()
assert hashlib.sha256(cap).hexdigest()=='452927c3ea0d745bfe66b151f73b76ebcb4f695003255e1aa8e9d51fd63c727f'
code=zlib.decompress(cap[0x1c6220:])
B=0x20100
def trial(spd,status,platform,policy,ccm,transient=False,step=None):
 u=Uc(UC_ARCH_ARM,UC_MODE_THUMB)
 u.mem_map(0x20000,0x50000)
 u.mem_write(B,code)
 def put(addr,val,n=4):u.mem_write(addr,int(val).to_bytes(n,'little'))
 put(0x2d8a8,0x34000)
 for i in [0x68,0xd4,0xd8]:put(0x34000+i,0x40001+i)
 put(0x33003,1,1);put(0x33024,16384)
 put(0x33038,spd[3],1);put(0x3303a,spd[232]&31,1)
 u.mem_write(0x3305e,spd[512:514]);u.mem_write(0x33067,spd[521:551]);u.mem_write(0x33090,spd[198:202])
 u.mem_write(0x33086,spd[552:554])
 u.reg_write(UC_ARM_REG_SP,0x60000);u.reg_write(UC_ARM_REG_LR,0x50001)
 pm={8:status,10:2 if status==8 else 0,0x2f:0x5e,0x32:0x80,0x33:0,0x29:0x80,0x2a:0x88}
 cfg={0x288f8a28:platform,0x4f744b91:policy,0x259ddcbd:ccm,0x35f1121e:step}
 log=[];tokens=[];errs=[];reads=[];phase=''
 def hook(u,addr,size,_):
  nonlocal phase
  pc=addr-B
  if pc in [0x4ad4,0x508c,0x5520,0x42bc]:phase=hex(pc)
  if pc==0x4b32 or pc==0x4d06:
   u.reg_write(UC_ARM_REG_PC,addr+3);return
  a,b,c=[u.reg_read(i) for i in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2)]
  ret=0
  if addr==0x40068: pass
  elif addr in [0x400d4,0x400d8]:
   tokens.append('%08X'%a)
   if cfg.get(a)!=None:put(b,cfg[a],1);ret=1
  elif pc==0x60e0:ret=1
  elif pc==0x5fc0:ret=0x33000
  elif pc in (0x8e5c,0x5ff8,0x718c,0x8eb4,0x725c):pass
  elif pc==0x2110:errs.append('%08X'%a)
  elif pc==0x5514:
   put(c,pm.get(b,0),1)
   if b==8:reads.append(phase)
   if transient and phase=='0x5520' and b==8:pm[8]=pm[10]=0
  elif pc==0x573c:
   pm[b]=c&255;log.append((phase,b,c&255))
  else:return
  u.reg_write(UC_ARM_REG_R0,ret);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
 u.hook_add(UC_HOOK_CODE,hook)
 try:u.emu_start(B+0x5071,B+0x5082,count=20000)
 except Exception:print(hex(u.reg_read(UC_ARM_REG_PC)-B),log,tokens,errs);raise
 assert u.reg_read(UC_ARM_REG_PC)==B+0x5082
 return [' '.join(tokens),' '.join('%s:R%02X=%02X'%e for e in log),' '.join(errs),reads.count('0x5520'),int(('0x5520',50,128) in log)]
rows=[]
for name in ['SPDA001.BIN','SPDB001.BIN']:
 spd=(p.parent/'spd-audit'/name).read_bytes()
 for s,pl,pol,ccm in itertools.product([0,8,128],[None,0,1],[None,0,1],[None,0,1]):
  t=trial(spd,s,pl,pol,ccm)
  if len(rows)<2 or (pl==pol==ccm==0 and name.startswith('SPDA')):print(hex(s),t)
  rows.append([name,'%02X'%s,pl,pol,ccm]+t)
with (p/'matrix.csv').open('w',newline='',encoding='utf-8-sig') as f:
 w=csv.writer(f,delimiter=';');w.writerow(['SPD','R08','288F8A28','4F744B91','259DDCBD','UIDs','Simulated writes by stage','Events','R08 reads in 5520','R32=80']);w.writerows(rows)
for s in ('00','08','80'):
 z=[r for r in rows if r[1]==s];print(s,len(z),sum(r[-1] for r in z),set(r[-2] for r in z))
 assert len(z)==54 and all(r[-1]==int(s=='00') for r in z)
assert any('R29=C0' in r[6] and 'R2A=CC' in r[6] for r in rows)
assert any('R2F=5A' in r[6] for r in rows)
assert all(('0x508c:' not in r[6]) == (r[2]==1) for r in rows)
with (p/'transient.txt').open('w',encoding='utf-8') as fp:
 for s in (8,128):
  t=trial(spd,s,0,0,0,True)
  assert t[-1]==int(s==128)
  print('R08=%02X then 00'%s,t,file=fp)
with (p/'r2b.csv').open('w',newline='',encoding='utf-8-sig') as fp:
 w=csv.writer(fp,delimiter=';')
 w.writerow(['SPD','R08','35F1121E','UIDs','Simulated writes by stage','Events','R08 reads in 5520','R32=80'])
 for name in ['SPDA001.BIN','SPDB001.BIN']:
  spd=(p.parent/'spd-audit'/name).read_bytes()
  for s,step in itertools.product((0,8),range(8)):
   t=trial(spd,s,0,0,0,step=step)
   assert ('R2B=%02X'%(step<<3)) in t[1] and t[-1]==int(s==0)
   w.writerow([name,'%02X'%s,step]+t)

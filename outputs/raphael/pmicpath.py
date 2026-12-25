"""Replay Memory ABL offline, one synthetic channel with one DIMM. No physical I/O."""
from pathlib import Path
from unicorn import *
from unicorn.arm_const import *
import struct,zlib,hashlib,csv,itertools,re,collections
root=Path(__file__).resolve().parent
cap=(root/'../../work/bios17/fresh/test.cap').read_bytes()
assert hashlib.sha256(cap).hexdigest()=='452927c3ea0d745bfe66b151f73b76ebcb4f695003255e1aa8e9d51fd63c727f'
code=zlib.decompress(cap[0x1c6220:])
def replay(regs,tokens,status,after=None,slot='A',model_retry=False):
 u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(0x20000,0x70000)
 base=0x20100
 u.mem_write(base,code)
 def put(addr,v,n=4):u.mem_write(addr,v.to_bytes(n,'little'))
 u.reg_write(UC_ARM_REG_SP,0x70000);u.reg_write(UC_ARM_REG_LR,0x80001)
 put(0x2d8a8,0x51000);put(0x51068,0x55001)
 for off in (0xd4,0xd8):put(0x51000+off,0x55001+off)
 put(0x60024,1);put(0x60003,1,1)
 dimm=0x60038
 put(dimm,2,1);put(dimm+2,0,1);put(dimm+0x26,0x285,2)
 put(dimm+0x58,0x8c8a,2);put(dimm+0x5a,0x82,1)
 spd=(root.parent/'spd-audit'/('SPD'+slot+'001.BIN')).read_bytes()
 u.mem_write(0x60067,spd[521:551])
 tr=[];asked=[];rr=regs.copy();cnt=0
 def hook(u,addr,size,_):
  nonlocal cnt
  pc=addr-base
  a,b,c=[u.reg_read(i) for i in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2)]
  ret=0
  if pc==0x558a and model_retry and a==0x08000000:
   # Counterfactual only. Reuse the stock wait loop for 08, never ignore a fault.
   u.reg_write(UC_ARM_REG_PC,base+0x558d);return
  if pc==0x5514:
   val=rr[b]
   if b==8:val=status[min(cnt,len(status)-1)];cnt+=1
   tr.append('R%02X=%02X'%(b,val));put(c,val,1)
  elif pc==0x573c:
   tr.append('W%02X=%02X'%(b,c&255));rr[b]=c&255
   if b==0x32 and c&128:
    if after is None:u.emu_stop();return
    rr[10]=after
  elif pc==0x4f7c:tr.append('checks-complete');u.emu_stop();return
  elif pc==0x2110:tr.append('ASSERT:%08X'%a);u.emu_stop();return
  elif pc==0x60e0:ret=1
  elif pc==0x5fc0:ret=0x60000
  elif pc in (0x8e5c,0x5ff8) or addr==0x55000:pass
  elif pc==0x8eb4:tr.append('wait(%d)'%a)
  elif addr in (0x550d4,0x550d8):
   asked.append('%08X'%a)
   if a in tokens:put(b,tokens[a],1 if addr==0x550d4 else 2);ret=1
  else:return
  u.reg_write(UC_ARM_REG_R0,ret);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
 def intr(u,no,_):
  assert u.mem_read(u.reg_read(UC_ARM_REG_PC)-2,2)==b'\x1b\xdf'
  tr.append('SVC1B(%d)'%u.reg_read(UC_ARM_REG_R0))
 u.hook_add(UC_HOOK_CODE,hook);u.hook_add(UC_HOOK_INTR,intr)
 try:u.emu_start(base+0x5071,0x80000,count=6000)
 except UcError:print(tr,asked,hex(u.reg_read(UC_ARM_REG_PC)-base));raise
 assert tr[-1] in ['ASSERT:F0EC0517','W32=80','ASSERT:F0EC0644','ASSERT:F0EC0763','checks-complete'],tr
 return tr,asked,cnt
def load(file):
 raw=file.read_text().split('PMIC 48 xx')[1]
 return [int(x,16) if x!='xx' else None for row in re.findall(r'^R[0123]0 (.+)',raw,re.M)[:4] for x in row.split()]
reg=load(root.parent/'v21-20261224-063149/P21_005.TXT')
assert len(reg)==64 and reg[8]==8
if __name__=='__main__':
 cases=[]
 def test(name,t,s,reg=reg):
  tr,ask,num=replay(reg,t,s)
  cases.append([name,' '.join('%02X'%v for v in s),num,tr[-1],' '.join(ask),' '.join(tr)])
  return tr
 for slot in 'AB':
  for seq in [[8,0],[0,0],[0,8],[0,8,0],[0,128],[0,136,0]]:
   for ra in [0,2]:
    tr,ask,num=replay(reg,{},seq,ra,slot)
    cases.append([slot+' R0A=%02X'%ra,' '.join('%02X'%v for v in seq),num,tr[-1],' '.join(ask),' '.join(tr)])
    print(slot,seq,ra,tr[-1],num)
 for seq in [[0],[8,0],[128,0],[136,8,0],[128]*10+[0],[128]*11+[0]]:
  print(seq,test('sequence',{},seq))
 for ccm,policy,r2b,ext,status in itertools.product([0,1],[0,1],range(8),[0,1],[0,8]):
  tr=test('ccm%d policy%d r2b%d ext%d'%(ccm,policy,r2b,ext),{0x259ddcbd:ccm,0x4f744b91:policy,0x35f1121e:r2b,0x288f8a28:ext},[status])
  assert tr[-1]==('ASSERT:F0EC0517' if status else 'W32=80')
 for n in range(256):
  tr=test('R08',{},[n])
  assert tr[-1]==('ASSERT:F0EC0517' if n else 'W32=80')
  assert cases[-1][2]==(11 if n&128 else 1)
 with (root/'pmicpath.csv').open('w',newline='') as h:
  w=csv.writer(h);w.writerow(['case','R08 sequence last repeats','reads','result','token calls','simulated bus']);w.writerows(cases)
 print(len(cases),collections.Counter(x[3] for x in cases))
 with (root/'retry-model.csv').open('w',newline='') as h:
  w=csv.writer(h);w.writerow(['sequence','stock','stock reads','hypothesis','model reads'])
  for s in [[8]*n+[0] for n in range(1,13)]+[[8],[8,0x28],[0x28,0],[0x40,0],[0],[0x80,8,0],[8,0,8]]:
   a,_,na=replay(reg,{},s,2)
   b,_,nb=replay(reg,{},s,2,model_retry=True)
   w.writerow([' '.join('%02X'%v for v in s),a[-1],na,b[-1],nb])
   if s[0]==8 and s[-1]==0:
    assert b[-1]==('checks-complete' if len(s)<=11 else 'ASSERT:F0EC0517')
   if s in ([8],[8,0x28],[0x28,0],[0x40,0]):assert b[-1]=='ASSERT:F0EC0517'
   if s==[8,0,8]:assert b[-1]=='ASSERT:F0EC0644'

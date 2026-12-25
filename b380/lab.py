from pathlib import Path
import zlib,struct,hashlib,zipfile,re
def sha(x):return hashlib.sha256(x).hexdigest()
def load(p):
 with zipfile.ZipFile(p) as f:return f.read(max(f.infolist(),key=lambda x:x.file_size))
def parts(cap):
 for m in re.finditer(rb'\x10\0\0\0.\x02\0\0\x11\0\0\0',cap):
  a=m.start()
  t={k:a+v for k,v in struct.iter_unpack('<II',cap[a:a+144])}
  def get(n):return zlib.decompress(cap[t[n]:t[n]+250000])
  if 22 in t and 25 in t:
   yield a,t[25],get(22),get(25)
from capstone import *
d=Cs(CS_ARCH_ARM,CS_MODE_THUMB);d.detail=True
def ins(z,a):return next(d.disasm(z[a:a+4],a,1))
def target(z,a):return ins(z,a).operands[0].imm
def literal(z,a):
 i=ins(z,a);return struct.unpack_from('<I',z,((a+4)&~3)+i.operands[1].mem.disp)[0]

import csv,sys,collections
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_HOOK_CODE
from unicorn.arm_const import *
folder=Path(sys.argv[1]) if len(sys.argv)>1 else Path('firmware')
def branch(z,addr):
 assert ins(z,addr).mnemonic=='bl',hex(addr)
 return target(z,addr)
def describe(z):
 loc=z.index(b'HMCG')
 base,=[v-loc-48 for j in range(0,len(z)-28,4) if loc<(v:=int.from_bytes(z[j:j+4],'little'))<0x50000 and z[j:j+28]==struct.pack('<7I',v,v+16,v+32,v-48,v-32,v-16,0)]
 end=z.index(b'PMIC Send VR Enable')
 s=z.rfind(bytes.fromhex('2de9fe4f'),end-560,end)
 p=z.index(bytes.fromhex('08216a462846'),s,end)
 calls=[]
 for i in range(0,s,2):
  if z[i+1]&0xf8!=0xf0:continue
  t=next(d.disasm(z[i:i+4],i,1),None)
  if t and t.mnemonic=='bl' and t.operands[0].imm==s:calls.append(i)
 assert len(calls)==1,calls
 post=branch(z,calls[0]+4)
 rd=branch(z,p+6);wr=branch(z,z.index(bytes.fromhex('32212846'),p+110,end)+4)
 channel=branch(z,post+24);select=branch(z,post+34);data=branch(z,post+38);valid=branch(z,post+44)
 field=ins(z,p-8).operands[1].mem.disp-0x5a
 active=ins(z,valid+12).operands[1].mem.disp
 assert field in (0x34,0x38,0x40,0x44) and active in (0x20,0x24),(field,active)
 glob=literal(z,s+4);dbg=ins(z,s+14).operands[1].mem.disp
 delay=branch(z,z.index(bytes.fromhex('00060bd5'),p,end)+6) if p-s==0x56 else branch(z,p+0x1a)
 cmp=z.index(bytes.fromhex('a0f54d418439'),p,end)
 b380=z.find(bytes.fromhex('a0f533418039'),cmp,end)
 error=branch(z,(end-10 if b380>0 else cmp+24))
 return {k:v for k,v in locals().items() if type(v) is int}
def run(z,m,pmic,pre,after,r14=0,ra=2,transfer=False):
 u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(0x10000,0x80000)
 base=m['base'];u.mem_write(base,z)
 def put(addr,v,n=4):u.mem_write(addr,v.to_bytes(n,'little'))
 put(m['glob'],0x51000);put(0x51000+m['dbg'],0x55001)
 put(0x60000+m['active'],1);put(0x60003,1,1)
 dimm=0x60000+m['field']
 put(dimm,2,1);put(dimm+2,0,1);put(dimm+0x26,0x285,2)
 put(dimm+0x58,pmic,2);put(dimm+0x5a,0x82,1)
 u.mem_write(dimm+0x2f,b'5200 Series'.ljust(30,b'\0'))
 tr=[];enabled=False;result='';cnt=[0,0];r14reads=0
 def hook(u,addr,size,_):
  nonlocal result,enabled,r14reads
  pc=addr-base
  a,b,c=[u.reg_read(i) for i in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2)]
  ret=0
  if transfer and pc==m['cmp']+6 and u.mem_read(u.reg_read(UC_ARM_REG_SP),1)[0]==8:
   # Counterfactual in RAM only: invoke the existing clear path instead of rejecting ID.
   assert m['s']==0x5520 and pc==0x5606 and pmic==0x8c8a
   u.reg_write(UC_ARM_REG_PC,base+0x561f);return
  if pc==m['rd']:
   if b==8:
    seq=after if enabled else pre
    val=seq[min(cnt[enabled],len(seq)-1)];cnt[enabled]+=1
   elif b==0x14:val=r14 if not r14reads else 0;r14reads+=1
   elif b==10:val=ra
   else:assert b in (9,11,0x33),b;val=0
   tr.append('R%02X=%02X'%(b,val));put(c,val,1)
  elif pc==m['wr']:
   tr.append('W%02X=%02X'%(b,c&255))
   if b==0x32:assert c&255==128;enabled=True
  elif pc==m['error']:result='ASSERT %08X'%a;u.emu_stop();return
  elif pc==m['channel']:ret=1
  elif pc==m['data']:ret=0x60000
  elif pc==m['select'] or addr==0x55000:pass
  elif pc==m['delay']:tr.append('wait(%d)'%a)
  else:return
  u.reg_write(UC_ARM_REG_R0,ret);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
 u.hook_add(UC_HOOK_CODE,hook)
 for pc in (m['s'],m['post']):
  u.reg_write(UC_ARM_REG_SP,0x70000);u.reg_write(UC_ARM_REG_LR,0x80001)
  try:u.emu_start(base+pc+1,0x80000,count=4500)
  except Exception:print(hex(u.reg_read(UC_ARM_REG_PC)-base),tr,m);raise
  if result:break
  assert u.reg_read(UC_ARM_REG_PC)==0x80000 and enabled,(m,tr,hex(u.reg_read(UC_ARM_REG_PC)-base))
 assert cnt[0] and (cnt[1] or not enabled),(tr,result)
 return [*cnt,result or 'post-check returned',' '.join(tr)]
if __name__=='__main__':
 for a,b,c,z in parts(load(folder/'4016.zip')):
  m=describe(z)
  print(hex(a),run(z,m,0xb380,[8],[8,0]))


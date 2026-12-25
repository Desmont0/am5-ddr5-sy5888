"""Read-only, offline test. Simulates only R08 decision to first enable/ASSERT."""
from unicorn import *
from unicorn.arm_const import *
from pathlib import Path
import zlib,struct,hashlib,csv,itertools
root=Path(__file__).resolve().parent
cap=(root/'../../work/bios17/fresh/test.cap').read_bytes()
assert hashlib.sha256(cap).hexdigest()=='452927c3ea0d745bfe66b151f73b76ebcb4f695003255e1aa8e9d51fd63c727f'
cases=[
(0x1b6660,0x1c6120,0x5576,0x5514,0x573c,0x2110,0x38,0x68),
(0x2253a0,0x2361b0,0x7812,0x71f0,0x79d8,0x2884,0x38,0x48),
(0x977450,0x987790,0x6b1a,0x6350,0x6d18,0x22a8,0x44,0x4c),
(0xcf05b0,0xd01fb0,0x7348,0x6bec,0x750c,0x280c,0x44,0x48)]
def run(module,kind,card,pmic,status):
 u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(0x20000,0x70000)
 base=0x20100
 u.mem_write(base,code)
 def put(addr,v,n=4):u.mem_write(addr,v.to_bytes(n,'little'))
 for r,v in [(UC_ARM_REG_R4,0x60000),(UC_ARM_REG_R5,0),(UC_ARM_REG_SP,0x70000),(UC_ARM_REG_R11,0x50000)]:u.reg_write(r,v)
 put(0x50000,0x51000);put(0x51000+debug,0x55001)
 put(0x70008,0x80)
 dimm=0x60000+offset
 put(dimm,kind,1);put(dimm+2,card,1);put(dimm+0x26,module,2)
 put(dimm+0x58,pmic,2);put(dimm+0x5a,0x82,1)
 trace=[]
 def hook(u,addr,size,_):
  pc=addr-base
  a,b,c=[u.reg_read(i) for i in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2)]
  if pc==read:
   assert b in (8,0x14)
   trace.append('read%02X'%b)
   put(c,status if b==8 else 0,1)
  elif pc==write:
   trace.append('write%02X=%02X'%(b,c&255))
   if b==0x32:u.emu_stop();return
  elif pc==error:
   trace.append('ASSERT:%08X'%a);u.emu_stop();return
  elif addr!=0x55000:return
  u.reg_write(UC_ARM_REG_R0,0);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
 u.hook_add(UC_HOOK_CODE,hook)
 u.emu_start(base+entry+1,0x80000,count=300)
 assert trace[-1].startswith(('write32','ASSERT')),trace
 return ' '.join(trace)
rows=[]
for part16,part19,entry,read,write,error,offset,debug in cases:
 z=zlib.decompress(cap[part16+256:])
 code=zlib.decompress(cap[part19+256:])
 print(hex(part19),'CPUID offsets', [hex(i) for i in range(0,len(z)-3,4) if z[i:i+4]==bytes.fromhex('12 0f a6 00')])
 for m,k,c in [(0x0285,2,0),(0xcd84,2,0),(0xcd84,2,1),(0xcd84,3,0)]:
  for p,s in itertools.product((0x8c8a,0x618f,0xb380),(0,8,0x28,0x40)):
   trace=run(m,k,c,p,s)
   if m==0x285 and s==8:print(hex(p),trace)
   rows.append(['%08X'%part19,'%04X'%m,k,c,'%04X'%p,'%02X'%s,trace])
   match=(m,k,c)==(0xcd84,2,0) or (part19==0x987790 and p==0xb380)
   assert ('write32=80' in trace)==(s==0 or match)
   assert ('write14=01' in trace)==(s!=0 and match)
with (root/'branch.csv').open('w',newline='') as f:
 w=csv.writer(f);w.writerow('part19 module_word type raw_card PMIC_word R08 simulated_trace'.split());w.writerows(rows)
print(len(rows))

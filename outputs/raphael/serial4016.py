"""Offline test of ASUS 4016. Only the emulated CPU accesses simulated ports."""
import pathlib,struct,hashlib,zlib,sys
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_HOOK_CODE,UC_HOOK_INTR
from unicorn.arm_const import UC_ARM_REG_R0 as R,UC_ARM_REG_LR as LR,UC_ARM_REG_PC as PC,UC_ARM_REG_SP as SP
cap=pathlib.Path(sys.argv[1]).read_bytes()
assert hashlib.sha256(cap).hexdigest()=='452927c3ea0d745bfe66b151f73b76ebcb4f695003255e1aa8e9d51fd63c727f'
P={k:zlib.decompress(cap[0x197c00+v:]) for k,v in struct.iter_unpack('<II',cap[0x197c00:0x197c00+152])}
B,M,C=0x18100,0x20100,0x3a000
def run(console,force=0,mode=255,boot=0,filtering=0,base=0,ready=1):
 u=Uc(UC_ARCH_ARM,UC_MODE_THUMB)
 u.mem_map(0x10000,0x70000)
 u.mem_write(B,P[16]);u.mem_write(M,P[25])
 def put(a,v,n=4):u.mem_write(a,v.to_bytes(n,'little'))
 def get(a,n=4):return int.from_bytes(u.mem_read(a,n),'little')
 for a in [0x2d8a8,0x1e874]:put(a,C)
 for off,lit in [(0x68,0x42d8),(0x28,0x4238),(0x2c,0x423c)]:put(C+off,get(B+lit))
 put(C+0xd4,0x60001);put(C+12,0x60005);put(C+0x48,0x60009);put(C+0x4c,0x6000d)
 setup=[];phase=True
 tokens={0xddb759da:console,0x4b993a83:mode,0xa0903f98:filtering,0xfff9f34d:0,0x95dc6839:base}
 data=bytearray();ports=set();reads=set()
 def hook(u,a,size,_):
  p=u.reg_read(R)
  if a==0x60000:
   if p in tokens: put(u.reg_read(R+1),tokens[p],1)
   u.reg_write(R,int(p in tokens))
  elif a==0x60004:
   assert u.reg_read(R+1)==0x50df4
   put(u.reg_read(R+2),force<<9)
  elif a==0x60008:put(u.reg_read(R+2),0)
  elif a==0x6000c:pass
  else:return
  u.reg_write(PC,u.reg_read(LR))
 def svc(u,no,_):
  op=get(u.reg_read(PC)-2,1);p=u.reg_read(R)
  if op==0x1c:put(p,boot);return
  port,hi,ptr,width,kind=struct.unpack('<5I',u.mem_read(p,20))
  assert (hi,width,kind)==(0xfffd,1,6)
  if phase and op==0x26:put(ptr,0x60 if port%8==5 else 0,1)
  elif phase and op==0x27:setup.append((hex(port),get(ptr,1)))
  elif op==0x26:reads.add(port);put(ptr,0x60 if ready else 0,1)
  elif op==0x27:ports.add(port);data.append(get(ptr,1))
  else:raise ValueError(op)
  u.reg_write(R,0)
 u.hook_add(UC_HOOK_CODE,hook);u.hook_add(UC_HOOK_INTR,svc)
 u.reg_write(SP,0x70000);u.reg_write(LR,0x61001)
 u.emu_start(B+0x2d91,0x61000,count=5000)
 assert u.reg_read(PC)==0x61000
 phase=False
 if (console,force,mode,filtering,base,ready)==(1,0,255,0,0,1):print('init',setup)
 u.reg_write(R,0xf0ec0517)
 u.emu_start(M+0x2111,M+0x212a,count=50000)
 pc=u.reg_read(PC)
 print('inputs',console,force,mode,boot,filtering,base,ready,'gate',get(C+0x125,1),'read',list(map(hex,reads)),'write',list(map(hex,ports)),repr(bytes(data)),'pc',hex(pc))
 return bytes(data)
print('console force mode boot filter base ready')
for args,expected in [((0,),0),((1,),1),((0,1),1),((1,0,2,0),0),((1,0,2,1),1),((1,0,255,0,1),0),((1,0,255,0,0,1),1),((1,0,255,0,0,0,0),0)]:
 assert run(*args)==b'ASSERT on File[F0EC] Line[517]\r\n'*expected
u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(0x10000,0x70000);u.mem_write(M,P[25])
u.reg_write(SP,0x70000);u.reg_write(R,0x68000)
u.emu_start(M+0x181d,0x61000,count=1000)
print('after event handler, PC relative to part 19h',hex(u.reg_read(PC)-M))
assert u.reg_read(PC)-M in (0x1864,0x1866)
for token in [0xddb759da,0xfff9f34d,0xa0903f98]:
 import re
 print(hex(token),[(hex(m.start()),int.from_bytes(cap[m.end():m.end()+4],'little')) for m in re.finditer(re.escape(struct.pack('<I',token)),cap)])

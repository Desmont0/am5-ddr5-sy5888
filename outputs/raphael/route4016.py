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
print('Protocol',uuid.UUID(bytes_le=b[0xc3e0:0xc3f0]))
print('Setup',uuid.UUID(bytes_le=b[0xc430:0xc440]),b[0xc580:0xc596].decode('utf-16le'))
P={k:zlib.decompress(cap[0x197c00+v:]) for k,v in struct.iter_unpack('<II',cap[0x197c00:0x197c00+152])}
print('Cold/warm',P[16][0x66b4:0x66f0:4].hex(' '))
for m in re.finditer(bytes.fromhex('061701208000'),cap):
 a=m.start()+16
 print('eSPI',hex(a),[(i,hex(struct.unpack_from('<H',cap,a+26+i*2)[0]),cap[a+10+i]) for i in [0,15]])
def dxe(a9,aa,ab,espi,other):
 u=Uc(UC_ARCH_X86,UC_MODE_64);u.mem_map(0x100000,0x200000)
 base,S,T=0x100000,0x200000,0x210000
 u.mem_write(base,b)
 u.mem_write(S+0xa9,bytes([a9,aa,ab]));u.mem_write(S+0x2dc,bytes([espi]));u.mem_write(S+0x62,bytes([other]))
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
  elif a==base+0x5df4:u.reg_write(UC_X86_REG_RAX,255)
  elif T+0x1000<=a<=T+0x1200:
   off=a-T-0x1000
   if off in [0x90,0xa0,0xb0,0xc0]:
    key=u.reg_read(UC_X86_REG_R8)&0xffffffff
    out[key]=(u.reg_read(UC_X86_REG_RDX)&255,off,u.reg_read(UC_X86_REG_R9)&((1<<(8 if off<=0xa0 else 16 if off==0xb0 else 32))-1))
   u.reg_write(UC_X86_REG_RAX,0)
 u.hook_add(UC_HOOK_CODE,hook)
 u.emu_start(base+0x7e08,base+0x9514,count=8000)
 assert u.reg_read(UC_X86_REG_RIP)==base+0x9514
 return out
for x in [(2,255,255,15),(0,255,255,0),(1,255,255,1),(1,1,1,15),(1,2,0,15)]:
 o=dxe(*x,15)
 assert o==dxe(*x,0)==dxe(*x,1)
 print('A9 AA AB 2DC',x,' '.join(f'{k:08X} priority={v[0]} method=+{v[1]:x} val={v[2]:02x}' for k,v in o.items() if k in [0xddb759da,0x4b993a83,0xaf6d3a6f,0x87958b5a]) or 'no overrides')
for key in [0xddb759da,0x87958b5a,0x6bbc4388]:
 print(f'{key:08X}',[(hex(m.start()),cap[m.end()]) for m in re.finditer(re.escape(struct.pack('<I',key)),cap)])
def smn(val):
 u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(0x10000,0x200000)
 B,C=0x18100,0x3a000
 u.mem_write(B,P[16])
 u.mem_write(0x1e874,struct.pack('<I',C));u.mem_write(C+12,P[16][0x421c:0x4220])
 u.reg_write(UC_ARM_REG_R5,0x1e874);u.reg_write(UC_ARM_REG_SP,0x74000)
 u.mem_write(0x150df4,struct.pack('<I',val))
 def intr(u,no,_):
  assert u.reg_read(UC_ARM_REG_R0)==0
  assert u.mem_read(u.reg_read(UC_ARM_REG_PC)-2,2)==b'\x04\xdf'
  u.reg_write(UC_ARM_REG_R0,0x100000)
 u.hook_add(UC_HOOK_INTR,intr)
 u.emu_start(B+0x2dd1,B+0x2de6,count=200)
 assert u.reg_read(UC_ARM_REG_PC)==B+0x2de6
 return u.reg_read(UC_ARM_REG_R6)
bits=[i for i in range(32) if smn(1<<i)]
print('SMN 50DF4 single-bit tests, set R6:',bits)
assert bits==[9]
def env(espi,sio):
 u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(0x10000,0x70000)
 B,C=0x20100,0x3a000
 u.mem_write(B,P[31])
 def put(p,v):u.mem_write(p,struct.pack('<I',v))
 put(0x2aba8,C)
 for off in [0xd0,0xd4,0xc4,0x44]:put(C+off,0x60001+off)
 u.reg_write(UC_ARM_REG_SP,0x70000)
 log=[]
 def hook(u,a,size,_):
  r=u.reg_read(UC_ARM_REG_R0);p=u.reg_read(UC_ARM_REG_R1)
  if a==0x600d0:
   if r in [0x87958b5a,0x6bbc4388]:
    put(p,espi if r==0x87958b5a else sio);u.reg_write(UC_ARM_REG_R0,1)
   else:u.reg_write(UC_ARM_REG_R0,0)
  elif a==0x600c4:
   assert (r,p)==(0x1706,0x2001)
   put(u.reg_read(UC_ARM_REG_R3),0x70)
   put(struct.unpack('<I',u.mem_read(u.reg_read(UC_ARM_REG_SP),4))[0],0x62000)
   u.reg_write(UC_ARM_REG_R0,1)
  elif a==0x600d4:u.reg_write(UC_ARM_REG_R0,0)
  elif a==0x60044:u.mem_write(r,cap[0x386ee0:0x386f50])
  elif a==B+0x45fc:log.append('eSPI-init')
  else:return
  u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
 def intr(u,no,_):
  op=u.mem_read(u.reg_read(UC_ARM_REG_PC)-2,1)[0]
  if op==6:return
  assert op in (0x26,0x27)
  port,hi,ptr,width,kind=struct.unpack('<5I',u.mem_read(u.reg_read(UC_ARM_REG_R0),20))
  if op==0x26:u.mem_write(ptr,b'\x10');log.append('read-2F=10')
  else:log.append('%02X=%02X'%(port&65535,u.mem_read(ptr,1)[0]))
 u.hook_add(UC_HOOK_CODE,hook);u.hook_add(UC_HOOK_INTR,intr)
 u.emu_start(B+0xaa3,B+0xac0,count=2000)
 assert u.reg_read(UC_ARM_REG_PC)==B+0xac0
 print('87958B5A',espi,'6BBC4388',sio,log)
 assert ('eSPI-init' in log)==bool(espi) and ('2F=14' in log)==bool(sio)
for e in [0,1]:
 for s in [0,1]:env(e,s)


"""Compare Memory ABL offline. Original archives as named in compare-versions.csv.
Pass an optional directory of inputs. Use only the listed archives. No hardware I/O."""
import sys
from pathlib import Path
from unicorn import *
from unicorn.arm_const import *
import struct,zlib,hashlib,csv,itertools,re,collections
root=Path(__file__).resolve().parent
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
def replay(regs,tokens,status,after=None,slot='A',model_retry=False):
 u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(0x20000,0x70000)
 base=0x20100
 u.mem_write(base,code)
 def put(addr,v,n=4):u.mem_write(addr,v.to_bytes(n,'little'))
 u.reg_write(UC_ARM_REG_SP,0x70000);u.reg_write(UC_ARM_REG_LR,0x80001)
 put(globalptr,0x51000);put(0x51068,0x55001)
 for off in (0xd4,0xd8):put(0x51000+off,0x55001+off)
 put(0x60000+field-0x14,1);put(0x60003,1,1)
 dimm=0x60000+field
 put(dimm,2,1);put(dimm+2,0,1);put(dimm+0x26,0x285,2)
 put(dimm+0x58,0x8c8a,2);put(dimm+0x5a,0x82,1)
 spd=bytes(521)+b'5200 Series'.ljust(30,b'\0')
 u.mem_write(dimm+0x2f,spd[521:551])
 tr=[];asked=[];rr=regs.copy();cnt=0
 def hook(u,addr,size,_):
  nonlocal cnt
  pc=addr-base-delta
  a,b,c=[u.reg_read(i) for i in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2)]
  ret=0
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
  elif pc==err:tr.append('ASSERT:%08X'%a);u.emu_stop();return
  elif pc==0x60e0:ret=1
  elif pc==0x5fc0:ret=0x60000
  elif pc in (selectch,0x5ff8) or addr==0x55000:pass
  elif pc==wait:tr.append('wait(%d)'%a)
  elif addr in (0x550d4,0x550d8):
   asked.append('%08X'%a)
   if a in tokens:put(b,tokens[a],1 if addr==0x550d4 else 2);ret=1
  else:return
  u.reg_write(UC_ARM_REG_R0,ret);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
 def intr(u,no,_):
  assert u.mem_read(u.reg_read(UC_ARM_REG_PC)-2,2)==b'\x1b\xdf'
  tr.append('SVC1B(%d)'%u.reg_read(UC_ARM_REG_R0))
 u.hook_add(UC_HOOK_CODE,hook);u.hook_add(UC_HOOK_INTR,intr)
 try:u.emu_start(base+0x5071+delta,0x80000,count=6000)
 except UcError:print(tr,asked,hex(u.reg_read(UC_ARM_REG_PC)-base));raise
 assert tr[-1] in ['ASSERT:F0EC0517','W32=80','ASSERT:F0EC0644','ASSERT:F0EC0763','checks-complete'],tr
 return tr,asked,cnt

reg=list(bytes.fromhex('00 40 00 00 00 00 00 00 08 00 02 00 00 00 00 00 00 00 00 00 00 2C 20 00 00 04 00 05 60 00 60 60 CF 78 63 00 00 78 63 78 63 80 88 42 20 22 04 5E 00 00 80 00 0E 00 00 00 00 5A 00 02 8F 61 00 80'))
work=Path(sys.argv[1]) if len(sys.argv)>1 else root/'../../work/agesaCompare'
details=[];summary=[];diff=[];tested={}
versions={'3067':'1.2.0.2b','3287':'1.2.0.3g','3602':'1.2.7.0','3842':'1.3.0.0a','3881':'1.3.0.1b','4004':'1.3.0.1d','4016':'1.3.0.1f Patch A'}
for p in sorted((p for p in work.iterdir() if p.suffix.lower()=='.zip'),key=lambda p:p.stem):
 v=p.stem
 if v in versions:
  board='ASUS PRIME B650M-R';bios=v;ver=versions[v]
 elif v.startswith('B850'):
  board='ASUS PRIME B850M-'+('K' if 'K' in v else 'A WIFI');bios=v[-4:];ver=versions['40'+bios[-2:]]
 elif v.startswith('MSI'):
  board='MSI PRO B650M-P';bios='7E27v'+('1J3' if v=='MSI' else '1J4');ver=versions['4004' if v=='MSI' else '4016']
 else:
  board='ASRock B650'+('M' if v=='B650M' else '')+' Pro RS';bios='4.60' if v=='RS460' else '4.70';ver=versions['4004' if v=='RS460' else '4016']
 x=load(p)
 if v=='4016':assert sha(x)=='452927c3ea0d745bfe66b151f73b76ebcb4f695003255e1aa8e9d51fd63c727f'
 cp=bytes.fromhex('000fa600' if v=='3067' else '120fa600')
 matches=[t for t in parts(x) if cp in t[2]]
 assert len({sha(t[3]) for t in matches})==1
 a,b,c,code=matches[0]
 s=code.index(b'PMIC Send VR Enable')-0x154
 delta=s-0x5520
 field=ins(code,s+0x4e).operands[1].mem.disp-0x5a
 assert field in (0x34,0x38) and ins(code,target(code,s+0x2e)+12).operands[1].mem.disp==field-0x14
 globalptr=literal(code,s+4)
 selectch,wait,err=[target(code,s+i)-delta for i in [0x24,0x6e,0xf8]]
 assert target(code,s-0x4a6)==s and target(code,s+0x5c)==s-12
 assert code[s+0x68:s+0x6c]==bytes.fromhex('00060bd5')
 assert code[s-0x11e4:s-0x11e0]==bytes.fromhex('10f03c0f')
 assert literal(code,s-0x9f0)==3000000 and literal(code,s+0x60)==1000000
 assert ins(code,target(code,s+0x6e)+2).op_str=='#0x1b'
 assert code[s+0xe0:s+0xe6]==bytes.fromhex('a0f54d415384') or (ins(code,s+0xe0).op_str.endswith('#0xcd00') and ins(code,s+0xe4).op_str.endswith('#0x84'))
 names=re.findall(rb'HMCG\w+',code)
 assert len(names)==6
 variants=[([0,0],0),([8,0],2),([128,0,0],0),([0,8],2),([0,8,0],2),([0,0],2),([136,8,0],2),([0,128],0),([0,8,0],0),([128]*11,0),([0,8],0),([8],0)]
 for seq,ra in variants:
  tr,ask,count=replay(reg,{},seq,ra)
  assert count and tr[0]=='W32=00' and ('W32=80' in tr or tr[-1]=='ASSERT:F0EC0517'),tr
  key=(tuple(seq),ra)
  tested.setdefault(key,set()).add((tuple(tr),tuple(ask)))
  details.append([v,' '.join('%02X'%i for i in seq),ra,count,tr[-1],' '.join(tr),' '.join(ask)])
 summary.append([p.name,board,bios,ver,sha(p.read_bytes()),sha(x),hex(a),cp[::-1].hex(),hex(b),len(code),sha(code),hex(s),' '.join(i.decode() for i in names)])
 print(v,sha(code)[:12],details[-1][4])
 if v.startswith('B850'):
  y=load(next(q for q in work.iterdir() if q.stem=='40'+bios[-2:] and q.suffix.lower()=='.zip'))
  for k,o in struct.iter_unpack('<II',x[a:a+152]):
   assert x[a:a+152]==y[a:a+152]
   assert zlib.decompress(x[a+o:a+o+200000])==zlib.decompress(y[a+o:a+o+200000])
  for off in [0x381400,0x38b200]:
   n=struct.unpack_from('<I',x,off+8)[0];assert n==struct.unpack_from('<I',y,off+8)[0]
   for i in range(n):
    if x[off+i]!=y[off+i]:diff.append([v,hex(off),hex(i),hex(y[off+i]),hex(x[off+i])])
print('patterns per case',[len(s) for s in tested.values()])
assert len(summary)==16 and len(details)==192 and all(len(s)==1 for s in tested.values())
for name,head,rows in [('versions','archive,board,bios,AGESA,archive sha256,image sha256,table payload,CPUID marker,compressed 19h,length,19h sha256,VR function,HMCG strings',summary),('runs','archive,R08 hex,R0A,count,result,model trace,UID reads',details),('board','archive,APCB offset,relative offset,B650M-R,B850M',diff)]:
 with (root/('compare-'+name+'.csv')).open('w',newline='',encoding='utf-8-sig') as h:
  w=csv.writer(h);w.writerow(head.split(','));w.writerows(rows)

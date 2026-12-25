"""ASUS 4016, offline experiment. No firmware image output or hardware access.
Place next to emulate.py. Requires unicorn 2.1.4 and capstone 5.
"""
from pathlib import Path
from capstone import Cs,CS_ARCH_ARM,CS_MODE_THUMB
from unicorn import *
from unicorn.arm_const import *
import csv,zlib,hashlib
root=Path(__file__).resolve().parent
cap=(root/'../../work/bios17/fresh/test.cap').read_bytes()
assert hashlib.sha256(cap).hexdigest()=='452927c3ea0d745bfe66b151f73b76ebcb4f695003255e1aa8e9d51fd63c727f'
dis=Cs(CS_ARCH_ARM,CS_MODE_THUMB)
dis.detail=True
def calls(buf,addr):
 return [i.operands[0].imm for i in dis.disasm(buf,addr) if i.mnemonic=='bl']
def candidate(b,a):
 # Preserve both original helper targets. r6 starts at 10 and stops at 0,
 # so it needs no 16-bit truncation on each decrement.
 assert b[:8].hex()=='9df8000000060bd5' and b[24:].hex()=='761e3604360cefd1'
 body=bytearray(b[8:24])
 for j in (4,14):
  low=int.from_bytes(body[j:j+2],'little')
  assert low&2047>=2
  body[j:j+2]=(low-2).to_bytes(2,'little')
 new=b[:4]+bytes.fromhex('082801d0000609d5')+body+b[24:26]+b[30:]
 assert len(new)==len(b) and calls(new,a)==calls(b,a)
 assert [i.operands[0].imm for i in dis.disasm(new,a) if i.mnemonic in ('beq','bpl','bne')]==[a+12,a+32,a]
 return new
def run_loop(buf,a):
 delay,read=calls(buf,a)
 u=Uc(UC_ARCH_ARM, UC_MODE_THUMB)
 u.mem_map(0x1000,0x20000)
 u.mem_write(a,buf)
 u.reg_write(UC_ARM_REG_SP,0x20000)
 def hook(u,addr,size,_):
  if addr==read:
   assert u.reg_read(UC_ARM_REG_R1)==8 and u.reg_read(UC_ARM_REG_R2)==0x20000
   k=min(len(values)-1,len(seen))
   seen.append(values[k])
   u.mem_write(0x20000,bytes([values[k]]))
  else:assert addr==delay
  for r in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3):u.reg_write(r,0xdead)
  u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
 for loc in (read,delay):u.hook_add(UC_HOOK_CODE,hook,begin=loc,end=loc)
 def run(seq):
  nonlocal values,seen
  values=seq
  seen=[seq[0]]
  u.reg_write(UC_ARM_REG_R6,10)
  u.mem_write(0x20000,bytes([seq[0]]))
  u.emu_start(a|1,a+32,count=300)
  assert u.reg_read(UC_ARM_REG_PC)==a+32
  return len(seen),seen[-1]
 values=seen=None
 return run
seqs=[[v] for v in range(256)]+[[8,v] for v in range(256)]+[[8]*n+[0] for n in range(2,12)]+[[128,0],[128,8,0],[8,128,0]]
rows=[]
for off,a in [(0x1c6120,0x5584),(0x2361b0,0x7820),(0x987790,0x6b28),(0xd01fb0,0x7358)]:
 z=zlib.decompress(cap[off+256:])
 assert z[a-2:a].hex()=='0a26'
 old=z[a:a+32];new=candidate(old,a)
 orig,modified=run_loop(old,a),run_loop(new,a)
 for seq in seqs:
  pair=[orig(seq),modified(seq)]
  for policy,res in enumerate(pair):
   k=0
   while k<10:
    v=seq[min(k,len(seq)-1)]
    if not (v&128 or (policy and v==8)):break
    k+=1
   assert res==(k+1,seq[min(k,len(seq)-1)])
  if len(seq)==1:assert pair[0][1]==pair[1][1]
  rows.append([hex(off),hex(a),' '.join('%02X'%x for x in seq),*pair[0],*pair[1]])
with (root/'retry_loops.csv').open('w',newline='') as f:
 w=csv.writer(f);w.writerow('part offset input_hex_repeat_last stock_reads stock_final_dec trial_reads trial_final_dec'.split());w.writerows(rows)
print('paired loops',len(rows))
# Actual surrounding sequence for the first candidate only. Stubbed transport.
src=(root/'emulate.py').read_text().split('rows=[]')[0]
anchor='   put(c,pm.get(b,0),1)'
assert src.count(anchor)==1
exec(src.replace(anchor,'''   if b==8 and phase=='0x5520':
    val=seq[min(len(seq)-1,reads.count(phase))]
    pm[8]=val
    pm[10]=2 if val==8 else 0
'''+anchor))
original=code
a=0x5584
variant=original[:a]+candidate(original[a:a+32],a)+original[a+32:]
with (root/'retry_agesa.csv').open('w',newline='') as f:
 w=csv.writer(f);w.writerow('DIMM input_hex_repeat_last version tokens writes events reads enable'.split())
 for mod in 'AB':
  spd=(root.parent/'spd-audit'/('SPD'+mod+'001.BIN')).read_bytes()
  for seq in [[0],[8],[8,0],[8,8,0],[8]*10+[0],[8]*11+[0],[8,4],[8,40],[8,64],[8,255],[128,0],[0,8]]:
   for label,code in [('original',original),('trial',variant)]:
    out=trial(spd,seq[0],0,0,0)
    if seq==[0,8]:assert out[-2]==1
    if seq[0]==8:assert out[-1]==int(label=='trial' and 0 in seq[:11])
    w.writerow([mod,' '.join('%02X'%x for x in seq),label,*out])
    if mod=='A':print(label,seq,out[-2:],out[2])

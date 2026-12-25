"""Synthetic PMIC model only. No driver, SMBus or CAP output."""
from pathlib import Path
import re
base=Path(__file__).resolve().parent
raw=(base.parent/'v24-logs/P24_001.TXT').read_text()
copies=[bytes.fromhex(' '.join(re.findall(r'^R[456]0 (.*)$',block,re.M))) for block in
        re.findall(r'READ[12] @4[A8] n=48\n((?:R[456]0 .*\n){3})',raw)]
assert len(copies)==4 and len(set(copies))==1 and len(copies[0])==48
v=copies[0]
nominal={0x21:0x45,0x22:0x46,0x25:0x49,0x26:0x4a,0x27:0x4b,0x28:0x4c,0x29:0x4d,0x2a:0x4e,0x20:0x50,0x2b:0x51,0x2c:0x5d,0x2d:0x5e}
live=bytes.fromhex(' '.join(re.findall(r'^R[23]0 (.*)$',raw.split('BEFORE')[0],re.M)[:2]).replace('xx','00'))
assert all(live[i-32]==v[j-64] for i,j in nominal.items())
print('common fields:',len(nominal),'on/off:',v[:3].hex(),v[24:27].hex())
src=(base/'emulate.py').read_text().split('rows=[]')[0]
anchor='  if pc==0x4b32 or pc==0x4d06:'
assert src.count(anchor)==1
exec(src.replace(anchor,'''  if pc==0x55a4 and mode=='lab' and pm[8]==8:
   # External qualification is a lab precondition, not inferred from R08.
   if not qualified or not vin_ok or not transport or pm[10]!=2 or other or pm[0x32]!=0:
    audit.append('ineligible')
   else:
    audit.append('mock R10=08')
    if ack:
     for pair in samples:
      audit.append(str(pair))
      if pair!=(0,0):break
     else:
      if len(samples)==2:
       pm[8]=pm[10]=0
       put(u.reg_read(UC_ARM_REG_SP),0,1)
  if pc==0x573c and phase=='0x5520' and u.reg_read(UC_ARM_REG_R1)==0x32 and u.reg_read(UC_ARM_REG_R2)==128 and late:
   pm[8]=8
   pm[10]=2
'''+anchor))
tests={'unqualified':dict(qualified=False),'bad_input':dict(vin_ok=False),
 'transport_error':dict(transport=False),'other_fault':dict(other=True),
 'write_failed':dict(ack=False),'still_set':dict(samples=[(8,2),(8,2)]),
 'reasserted':dict(samples=[(0,0),(8,2)]),'partial':dict(samples=[(0,2),(0,0)]),
 'read_error':dict(samples=[(0,0),None]),'cleared':dict(),
 'fault_only_after_enable':dict(late=True),'mixed':dict(initial=0x28)}
with (base/'ack_lab.csv').open('w',newline='') as f:
 w=csv.writer(f);w.writerow('DIMM case mode synthetic_gate enable events writes'.split())
 for mod in 'AB':
  spd=(base.parent/'spd-audit'/('SPD'+mod+'001.BIN')).read_bytes()
  for case,params in tests.items():
   for mode in ('stock','lab'):
    qualified=vin_ok=transport=ack=True
    initial=8
    late=other=False
    samples=[(0,0),(0,0)]
    globals().update(params)
    audit=[]
    result=trial(spd,initial,0,0,0)
    assert result[-1]==int(mode=='lab' and case in ('cleared','fault_only_after_enable'))
    if late and mode=='lab':assert 'F0EC0644' in result[2]
    w.writerow([mod,case,mode,' '.join(audit),result[-1],result[2],result[1]])
    if mod=='A' and mode=='lab':print(case,result[-1],result[2])

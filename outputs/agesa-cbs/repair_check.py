"""Offline only. Reuse the local AGESA harness without invoking its CSV generation."""
from pathlib import Path
import csv,itertools,collections
base=Path(__file__).parent
src=(base/'emulate.py').read_text().split('rows=[]')[0]
anchor='   pm[b]=c&255;log.append((phase,b,c&255))'
assert src.count(anchor)==1
src=src.replace(anchor,anchor+'''
   if b==0x32 and c&255==0 and scenario in ('after_disable','gone_before_read'):
    pm[8]=8 if scenario=='after_disable' else 0
    pm[10]=2 if pm[8] else 0
   if b==0x32 and c&255==128 and scenario=='after_enable':
    pm[8],pm[10]=8,2
''')
exec(src)
results=[]
for mod in 'AB':
 raw=(base.parent/'spd-audit'/f'SPD{mod}001.BIN').read_bytes()
 assert raw[198:200].hex()=='8a8c'
 for scenario in ['clear','persistent','after_disable','gone_before_read','after_enable']:
  for args in itertools.product([None,0,1],repeat=3):
   for ident in ['8a8c','8f61']:
    data=raw[:198]+bytes.fromhex(ident)+raw[200:]
    out=trial(data,8 if scenario in ('persistent','gone_before_read') else 0,*args)
    if ident=='8a8c': ref=out
    results.append([mod,scenario,*args,ident,*out,out==ref])
with (base/'repair_check.csv').open('w',newline='',encoding='utf-8-sig') as f:
 w=csv.writer(f,delimiter=';')
 w.writerow('DIMM scenario platform policy ccm PMIC_ID tokens writes events reads enable same_as_original'.split())
 w.writerows(results)
print(len(results),sum(not r[-1] for r in results))
print(collections.Counter((r[1],r[-2],r[-3],r[-4]) for r in results))
for r in results:
 if r[0]=='A' and r[2:5]==[0,0,0] and r[5]=='8f61':print(r[1],r[7],r[8])

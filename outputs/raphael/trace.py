"""Parse a saved text trace, without accessing any port."""
import re,sys
from pathlib import Path
codes={'517':'001C6120 / 00696120','448':'002361B0 / 007061B0','456':'00987790','638':'00D01FB0'}
def decode(line):
 m=re.search(r'(?:\bF0EC|File\[\s*(?:0x)?F0EC\s*\]\s*Line\[\s*(?:0x)?)0*(517|448|456|638)\b',line,re.I)
 if m:return 'candidate ASSERT in 4016: '+codes[m[1]]
 if re.search(r'PMIC_08|SwbOutput|SwbPowerGood|Resetting the error status|critical PMIC|F0EC0(?:644|763)',line,re.I):return 'context'
if __name__=='__main__':
 for path in sys.argv[1:]:
  b=Path(path).read_bytes()
  s=b.decode('utf-16' if b.startswith((b'\xff\xfe',b'\xfe\xff')) else 'utf-8-sig',errors='replace')
  count=0
  for i,line in enumerate(s.splitlines(),1):
   if tag:=decode(line):
    print(i,tag,line[:240]);count+=1
  print(path,'matching lines',count)


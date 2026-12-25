"""Read-only inventory and return-to-zero boundary test. Run with BIOS ZIP directory as argv[1]."""
import sys,csv
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent.parent))
from lab import load,folder,sha,parts,run,describe
x=load(folder/'4016.zip')
assert sha(x)=='452927c3ea0d745bfe66b151f73b76ebcb4f695003255e1aa8e9d51fd63c727f'
rows=[]
for a,b,c,z in parts(x):
 if sha(z)!='9ece7759f63e2a688b05bf6a6dfad2cfa163879d15c97a4a480e380a50b0f513':continue
 h=x[b-256:b]
 assert h[16:20]==b'$PS1' and h[48:52]==bytes([1,0,0,0]) and h[208:240].hex()==sha(z)
 print(hex(b-256),hex(b),sha(z),'signed flag=1')
 m=describe(z)
 for ra in [0,2]:
  for n in range(13):
   r=run(z,m,0x8c8a,[8],[8]*n+[0],ra=ra,transfer=True)
   assert r[1]==min(n+1,11)
   assert r[2]==('post-check returned' if n<11 else 'ASSERT F0EC0644')
   assert r[3].count('W14=01')==1+int(ra==2 and n<11)
   rows.append([hex(b-256),ra,n,*r])
assert len(rows)==52
with open('boundary.csv','w',newline='') as f:
 w=csv.writer(f)
 w.writerow(['header','R0A','consecutive late 08 before 00','pre reads','post reads','outcome','trace'])
 w.writerows(rows)
print(len(rows),'tests OK')

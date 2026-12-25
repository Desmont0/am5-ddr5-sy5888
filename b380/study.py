"""Run from this directory. python study.py [path-to-archives]"""
from lab import *
manifest={r['archive']:r['image sha256'] for r in csv.DictReader(open('versions.csv',encoding='utf-8-sig'))}
def save(name,cols,rows):
 with open(name+'.csv','w',encoding='utf-8-sig',newline='') as h:
  w=csv.writer(h);w.writerow(cols.split(','));w.writerows(rows)
inventory=[];memory=[];diff=[];traces=[];cache={}
ids=(0x8c8a,0x618f,0xb380)
for name in sorted(manifest):
 p=folder/name
 x=load(p)
 assert sha(x)==manifest[name]
 if p.stem=='4016':assert sha(x)=='452927c3ea0d745bfe66b151f73b76ebcb4f695003255e1aa8e9d51fd63c727f'
 for a,b,c,z in parts(x):
  lib=zlib.decompress(x[a+0x2a0:a+0x20000])
  tags=set(re.findall(rb'[ -~]{3,30}',lib))&{b'GNR',b'PHX',b'STX'}
  assert len(tags)==1 or (not tags and bytes.fromhex('000fa600') in c)
  tag=next(iter(tags),b'RPL*').decode()
  key=sha(z)
  if key not in cache:
   m=describe(z)
   checks=[run(z,m,i,[8],[0],ra=0) for i in ids]
   assert checks[0][1]==checks[1][1]==0
   assert (checks[2][1]>0)==(tag=='PHX')==(m['b380']>0)
   assert checks[2][3].startswith('R08=08 R14=00 W14=01 W32=80 R08=00') if tag=='PHX' else checks[2][3]=='R08=08'
   late=run(z,m,0x8c8a,[0],[8])
   assert late[:2]==[1,11] and late[2].startswith('ASSERT')
   cache[key]=(m,checks,late)
  m,checks,late=cache[key]
  inventory.append([p.name,sha(x),hex(a-256),tag,hex(b-256),key,hex(m['base']),hex(m['s']),hex(m['post']),hex(m['b380']) if m['b380']>0 else '',*[v[2] for v in checks],late[2]])
  if p.stem=='4016' and tag in ('RPL*','PHX') and not 0x600000<a<0x800000:
   for ident,transfer in [(0x8c8a,False),(0x618f,False),(0xb380,False)]+([(0x8c8a,True)] if tag=='RPL*' else []):
    for pre,after,ra,base14 in [([0],[0],0,0),([8],[0],0,0),([8],[0],2,0),([8],[8,0],2,0),([8],[8],2,0),([8],[0x40],0,0),([8],[0x80],0,0),([8],[0],0,0x20),([0x28],[0],0,0),([0x40],[0],0,0),([0x80,8],[0],0,0),([0x80]*11,[0],0,0),([0],[8],2,0)]:
     rr=run(z,m,ident,pre,after,base14,ra,transfer)
     if transfer and pre==[8]:
      if after==[8]:assert rr[2]=='ASSERT F0EC0644'
      if after[-1]==0:assert rr[2]=='post-check returned'
     fmt=lambda vs:' '.join('%02X'%i for i in vs)
     traces.append([tag,hex(ident),'model only' if transfer else 'stock',fmt(pre),fmt(after),hex(ra),hex(base14),*rr])
 if p.stem in ('4016','4004','B850K1816','B850K1804','B850A-WIFI1816','B850A-WIFI1804'):
  for off in (0x381400,0x38b200):
   n=struct.unpack_from('<I',x,off+8)[0]
   for hit in re.finditer(bytes.fromhex('0417400050000000'),x[off:off+n]):
    h=off+hit.start(); mask=struct.unpack_from('<H',x,h+14)[0]
    r=h+16
    while r<h+80 and x[r]:
     op,length=x[r:r+2]
     if op==4:
      assert length==4 and x[r+2:r+5]==b'\xff'*3 and r+5-h==65
      memory.append([p.name,hex(off),hex(h),f'{mask:04X}',hex(r+5),x[r:r+6].hex(' '),x[r+5]])
     r+=2+length
assert len(memory)==24 and len(traces)==91
for r in traces:
 if r[2]=='model only' and r[3] in ('08','80 08'):
  ref,=[q for q in traces if q[:3]==['PHX','0xb380','stock'] and q[3:7]==r[3:7]]
  assert r[7:9]==ref[7:9] and r[10]==ref[10] and r[9].split()[0]==ref[9].split()[0]
save('families','archive,image SHA256,table,tag,part 19h,19h SHA256,load base,enable,check,B380 cmp,8C8A pre08,618F pre08,B380 pre08,late08',inventory)
save('model','family,word,mode,before,after input,R0A after,initial R14,reads before,reads after,result,trace',traces)
save('pso','archive,APCB,record,mask,byte,PSO entry,max DIMMs per channel',memory)
print(len(inventory),'tables',len(cache),'unique',len(traces),'scenarios',len(memory),'PSO entries')
for tag in ('RPL*','GNR','PHX','STX'):
 rows=[r for r in inventory if r[3]==tag];print(tag,len(rows),len(set(r[0] for r in rows)),len(set(r[5] for r in rows)))
for r in traces:
 if r[2]=='model only':print(r[3:10])


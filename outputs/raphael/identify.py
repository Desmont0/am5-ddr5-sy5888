from pathlib import Path
import zlib,struct,hashlib
cap=(Path(__file__).resolve().parents[2]/'work/bios17/fresh/test.cap').read_bytes()
assert hashlib.sha256(cap).hexdigest()=='452927c3ea0d745bfe66b151f73b76ebcb4f695003255e1aa8e9d51fd63c727f'
for start in (0x197b00,0x206b00,0x667b00,0x6d6b00,0x959600,0xccc900):
 parts={k:start+v for k,v in struct.iter_unpack('<II',cap[start+256:start+256+19*8])}
 def read(n):return zlib.decompress(cap[parts[n]+256:])
 z=read(0x16)
 sigs=[('%08X'%i,'%08X'%int.from_bytes(z[i:i+4],'little')) for i in range(0,len(z)-3,4) if z[i+1]==15 and 0xa0<=z[i+2]<0xc0 and z[i+3]==0]
 print('table %08X part16 %08X part19 %08X sha256 %s'%(start,parts[0x16],parts[0x19],hashlib.sha256(read(0x19)).hexdigest()))
 print('CPUID candidates',sorted(set(v for i,v in sigs)),'exact offsets',[i for i,v in sigs if v=='00A60F12'],'Zen5 string',b'CpuZen5' in z, 'PHX string',b' Is PHX' in read(0x18))
print('microcode at 003B4500: %08X'%struct.unpack_from('<I',cap,0x3b4504)[0])


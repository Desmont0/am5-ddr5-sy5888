from pathlib import Path
import tarfile,io,shutil,subprocess,time
from pyfatfs.PyFat import PyFat
from pyfatfs.PyFatFS import PyFatFS
out=Path('console3')
out.mkdir(exist_ok=True)
name='pmic.apkovl.tar.gz'
with tarfile.open('prod2/'+name) as src,tarfile.open(out/name,'w:gz',format=tarfile.USTAR_FORMAT) as dst:
 for m in src:
  b=src.extractfile(m).read() if m.isfile() else b''
  if m.name=='etc/inittab':
   b=b.replace(b'tty2::respawn:/sbin/getty 38400 tty2\n',b'tty1::once:/bin/true\n')
   assert b'getty' not in b
  if m.name=='etc/pm.sh':
   b=b.replace(b'exec </dev/console >/dev/console 2>&1',b'if [ -c /dev/tty1 ]; then\n chvt 1 2>/dev/null || true\n exec </dev/tty1 >/dev/tty1 2>&1\nelse\n exec </dev/console >/dev/console 2>&1\nfi')
   (out/'READPM.SH').write_bytes(b)
  m.size=len(b)
  dst.addfile(m,io.BytesIO(b))
fn='console3.img'
cmd=[a.replace('PRIME_','PRIME ') for a in r'.\qemu\qemu-system-x86_64.exe -L qemu/share -machine q35 -m 1536 -accel tcg -cpu max -smbios type=2,product=PRIME_B650M-R -smbios type=0,version=4016 -smp 1 -bios uefi.fd -device qemu-xhci -drive if=none,id=stick,file=console3.img,format=raw -device usb-storage,drive=stick,bootindex=1 -nic none -display none -monitor stdio -no-reboot'.split()]
with subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=subprocess.DEVNULL) as p:
 try:
  for i in range(120):
   time.sleep(1)
   if p.poll()!=None:break
   p.stdin.write(f'screendump console3/c{i}.png\n'.encode());p.stdin.flush()
   if i==36:
    p.stdin.write(b'sendkey 2\n');p.stdin.flush()
 finally:
  if p.poll()==None:p.kill();p.wait()
 print(p.returncode)
with PyFatFS(fn,read_only=True) as fs:print(fs.readbytes('PMV2/RES1.TXT'),fs.readbytes('PMV2/STEP2.OK'))

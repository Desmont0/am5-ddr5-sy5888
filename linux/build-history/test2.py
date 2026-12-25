import subprocess,sys,time
from pathlib import Path
for i in range(int(sys.argv[1]),int(sys.argv[2])+1):
 log=f'v2test{i}.log'
 cmd=[a.replace('PRIME_','PRIME ') for a in r'.\qemu\qemu-system-x86_64.exe -L qemu/share -machine q35 -m 1536 -accel tcg -cpu max -smbios type=2,product=PRIME_B650M-R -smbios type=0,version=4016 -smp 2 -bios uefi.fd -device qemu-xhci -drive if=none,id=stick,file=v2.img,format=raw -device usb-storage,drive=stick,bootindex=1 -nic none -display none -serial file:LOG -no-reboot'.replace('LOG',log).split()]
 with subprocess.Popen(cmd) as p:
  for _ in range(120):
   time.sleep(1)
   if p.poll()!=None:break
   if i==7 and 'ALL SIX' in Path(log).read_text(errors='ignore'):break
  if p.poll()==None:p.kill();p.wait()
  s=Path(log).read_text(errors='ignore')
  print(i,p.returncode,s[-240:],flush=True)
  assert (i==7 and 'ALL SIX' in s) or (p.returncode==0 and f'REQUEST Linux reboot {i}:' in s)

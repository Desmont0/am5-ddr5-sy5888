from pathlib import Path
import gzip,sys,subprocess,shutil
sim='sim' in sys.argv
base=Path('sim2' if sim else 'prod2')
base.mkdir(exist_ok=True)
(base/'boot/grub').mkdir(parents=True,exist_ok=True)
if sim:shutil.copytree('stage',base,dirs_exist_ok=True)
opts=['rdinit=/pmearly','maxcpus=1','idle=poll','nomodeset module_blacklist=nouveau','pcie_aspm=off','maxcpus=1 idle=poll nomodeset module_blacklist=nouveau pcie_aspm=off','']
names=['initramfs','oneCPU','poll','noGPUdriver','aspmFirmware','combined','finished']
cfg='set timeout=7\nset default=0\n'
for i,(name,opt) in enumerate(zip(names,opts),1):
 if i>1:cfg+=f'if [ -f /PMV2/STEP{i-1}.OK ]; then\n'
 cfg+=f'set step={i}\nset how={name}\nset opt="{opt}"\n'
 if i>1:cfg+='fi\n'
cfg+='''menuentry "Linux Diagnostic v2 | AUTO $step : $how | 6 resets total" {
 linux /boot/vmlinuz-lts modules=loop,squashfs,sd-mod,usb-storage quiet pmstep=$step pmhow=$how reboot=warm,efi $opt ##SERIAL##
 if [ "$step" = "1" ]; then
  initrd /boot/initramfs-lts /boot/early.gz
 else
  initrd /boot/initramfs-lts
 fi
}
menuentry "Return to firmware" {
 exit
}
'''
(base/'grub.in').write_text(cfg)
s=Path('pm.sh').read_text().replace('PMLIVE','PMV2').replace('4016-28','4016-V2').replace('Linux Live','Linux Diagnostic v2')
s=s[:s.index(' 0:single')]+' '+'|'.join(f'{i}:{n}:warm,efi' for i,n in enumerate(names,1))+') ;;\n'+s[s.index(' *) stop "Boot'):]
s=s.replace('1 2 3 4 5;', '1 2 3 4 5 6;').replace('exit 1; }','if [ "$$" = 1 ]; then exec /bin/sh -i; fi; exit 1; }')
s=s.replace('# Previous POST','''[ "$onboard" = 1 ] || stop "Unexpected motherboard or BIOS"
echo "TEST $step / $how"
# Previous POST''')
s=s.replace('20 s','8 s').replace('-t 20','-t 8').replace('step/5','step/6')
s=s.replace('modprobe i2c-dev','''if [ "$step" = 7 ]; then
 ro
 echo "ALL SIX REQUESTS SAVED. P to power off, Enter for shell."
 read -r -n 1 key
 case "$key" in p|P) poweroff;; *) exec /bin/sh -i;; esac
 exit
fi
modprobe i2c-dev''')
s=s[:s.index('if [ "$step" = 0 ] ||')] +s[s.index('echo "Linux reset'):]
s=s.replace('save_logs() {','''{
 for p in /sys/devices/system/cpu/online /sys/devices/system/cpu/cpuidle/current_driver /sys/module/pcie_aspm/parameters/policy /sys/devices/system/cpu/cpu0/cpuidle/state*/name; do
  echo "$p=$(cat "$p" 2>/dev/null || echo unavailable)"
 done
 if [ -d /sys/module/nouveau ]; then echo nouveau=loaded; else echo nouveau=absent; fi
} >> /tmp/SYSTEM.TXT
save_logs() {''')
if sim:s=s.replace('-t 8 ','-t 1 ')
early=s[:s.index('# Previous POST')]+'''cat /proc/cmdline /proc/uptime /proc/modules /sys/devices/system/cpu/online >/tmp/SYSTEM.TXT
echo "initramfs only, SMBus skipped" >/tmp/PMIC.TXT
: >/tmp/I2CERR.TXT
probe=0
'''+s[s.index('{\n for p in /sys/devices'):]
early=early.replace('poweroff;;','poweroff -f;;').replace('esac; exit;','esac; exec /bin/sh -i;').replace('\nreboot\n','\nreboot -f\nexec /bin/sh -i\n')
init=subprocess.check_output(['tar','-xOf','stage/boot/initramfs-lts','init']).decode().split('# Setup network interfaces')[0]
assert 'tmp/apkovls' in init and 'reboot -f' in early
def record(name,data,ino,mode):
 b=name.encode()+b'\0'
 h=b'070701'+b''.join(('%08x'%x).encode() for x in [ino,mode,0,0,1,0,len(data),0,0,0,0,len(b),0])+b
 return h+b'\0'*(-len(h)%4)+data+b'\0'*(-len(data)%4)
(base/'boot/early.gz').write_bytes(gzip.compress(record('pmearly',(init+early).encode(),1,0o100755)+record('TRAILER!!!',b'',2,0)))
(base/'pm2.sh').write_bytes(s.encode())
builder=Path('build.py').read_text().replace("base=Path('stage')","").replace("Path('pm.sh')","(base/'pm2.sh')").replace('Path("grub.cfg")',"(base/'grub.in')").replace('PMLIVE','PMV2').replace('4016-28','4016-V2').replace("'usr/sbin/i2cdump','usr/sbin/i2cset','usr/sbin/i2ctransfer',","").replace("fn='usb.img'","fn='v2.img'\n assert not Path(fn).exists()")
exec(builder)

import io,tarfile,zlib,hashlib,sys,os
from pathlib import Path
from cryptography.hazmat.primitives import serialization,hashes
from cryptography.hazmat.primitives.asymmetric import padding
sim='sim' in sys.argv
base=Path('stage')
apk=Path('tools.apk').read_bytes()
def split(b):
 d=zlib.decompressobj(31); raw=d.decompress(b);return raw,d.unused_data,b[:len(b)-len(d.unused_data)]
sig,rest,_=split(apk)
ctrl,data,signed=split(rest)
def extract(b):
 t=tarfile.open(fileobj=io.BytesIO(b))
 return {x.name:t.extractfile(x).read() for x in t if x.isfile()}
serialization.load_pem_public_key(Path('rsa.pem').read_bytes()).verify(next(iter(extract(sig).values())),signed,padding.PKCS1v15(),hashes.SHA1())
assert hashlib.sha256(data).hexdigest().encode() in extract(ctrl)['.PKGINFO']
bins=extract(split(data)[0])
print("verified APK",list(bins)[-5:])
ovl=base/'pmic.apkovl.tar.gz'
with tarfile.open(ovl,'w:gz',format=tarfile.USTAR_FORMAT) as t:
 def put(name,b,mode=0o644,link=None):
  i=tarfile.TarInfo(name);i.mode=mode;i.size=len(b)
  if link:i.type=tarfile.SYMTYPE;i.linkname=link
  t.addfile(i,io.BytesIO(b))
 put('etc/inittab',b"""::sysinit:/sbin/openrc sysinit
::sysinit:/sbin/openrc boot
::wait:/sbin/openrc default
::once:/bin/sh /etc/pm.sh
tty0::once:/bin/true
ttyS0::once:/bin/true
tty2::respawn:/sbin/getty 38400 tty2
::ctrlaltdel:/sbin/reboot
::shutdown:/sbin/openrc shutdown
""")
 for level,svcs in [('sysinit','devfs dmesg mdev hwdrivers modloop'),('boot','modules sysctl hostname bootmisc syslog'),('shutdown','mount-ro killprocs savecache')]:
  for svc in svcs.split():put('etc/runlevels/'+level+'/'+svc,b'',0o777,'/etc/init.d/'+svc)
 put('etc/hostname',b'pmic-live\n')
 put('etc/conf.d/hwclock',b'clock_systohc="NO"\n')
 put('etc/pm.sh',Path('pm.sh').read_bytes(),0o755)
 for name in ['usr/sbin/i2cget','usr/sbin/i2cdetect','usr/sbin/i2cdump','usr/sbin/i2cset','usr/sbin/i2ctransfer','usr/lib/libi2c.so.0.1.1']:
  put('etc/pmtools/'+name.split('/')[-1],bins[name],0o755)
 put('etc/pmtools/libi2c.so.0',b'',0o777,'libi2c.so.0.1.1')
pm=base/'PMLIVE';pm.mkdir(exist_ok=True)
(pm/'SY58.TAG').write_bytes(b'PMIC-LIVE-4016-28\n')
(pm/'READPM.SH').write_bytes(Path('pm.sh').read_bytes())
cfg=Path("grub.cfg").read_text().replace('##SERIAL##','console=tty0 console=ttyS0,115200' if sim else 'console=tty0')
if sim:cfg=cfg.replace('set timeout=7','set timeout=1')
(base/'boot/grub/grub.cfg').write_text(cfg,newline='\n')
if sim:
 from pyfatfs.PyFat import PyFat
 from pyfatfs.PyFatFS import PyFatFS
 fn='usb.img'
 if not os.path.exists(fn):
  Path(fn).touch()
  with open(fn,'wb') as f:f.truncate(720*1024*1024)
  fat=PyFat();fat.mkfs(fn,32,label='LIVETEST');fat.close()
 with PyFatFS(fn) as fs:
  for p in base.rglob('*'):
   name=p.relative_to(base).as_posix()
   if p.is_dir():fs.makedirs(name,recreate=True)
   elif not fs.exists(name) or name in ['pmic.apkovl.tar.gz','boot/grub/grub.cfg','PMLIVE/READPM.SH']:
    with fs.openbin(name,'w') as f, p.open('rb') as r:
     while chunk:=r.read(1048576):f.write(chunk)
 fw=Path('qemu/share/edk2-x86_64-code.fd').read_bytes()
 Path('uefi.fd').write_bytes(b'\xff'*(4194304-len(fw))+fw)

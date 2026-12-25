#!/bin/sh
# Boot session runs from RAM. Persist only to this marked FAT stick.
if [ -c /dev/tty1 ]; then
 chvt 1 2>/dev/null || true
 exec </dev/tty1 >/dev/tty1 2>&1
else
 exec </dev/console >/dev/console 2>&1
fi
export PATH=/etc/pmtools:/usr/sbin:/usr/bin:/sbin:/bin
export LD_LIBRARY_PATH=/etc/pmtools
umask 077
stop() { echo "STOP: $*"; echo "No automatic reboot. Ctrl+Alt+Del returns to firmware."; sync; if [ "$$" = 1 ]; then exec /bin/sh -i; fi; exit 1; }
echo "=== SY5888 | Linux Diagnostic v2 | PMIC reads only ==="
step= how= opt=
for v in $(cat /proc/cmdline); do
 case "$v" in pmstep=*) step=${v#*=};; pmhow=*) how=${v#*=};; reboot=*) opt=${v#*=};; esac
done
case "$step:$how:$opt" in
 1:initramfs:warm,efi|2:oneCPU:warm,efi|3:poll:warm,efi|4:noGPUdriver:warm,efi|5:aspmFirmware:warm,efi|6:combined:warm,efi|7:finished:warm,efi) ;;
 *) stop "Boot parameters do not match test.";;
esac
mnt=
for tag in /media/*/PMV2/SY58.TAG; do
 [ -f "$tag" ] || continue
 [ "$(cat "$tag")" = PMIC-LIVE-4016-V2 ] || continue
 [ -z "$mnt" ] || stop "Ambiguous USB"
 mnt=${tag%/PMV2/*}
done
[ -n "$mnt" ] || stop "USB tag missing"
dev=$(awk -v m="$mnt" '$2==m && $3=="vfat" {print $1}' /proc/mounts)
case "$dev" in /dev/sd*) ;; *) stop "Not the FAT USB";; esac
case "$(readlink -f "/sys/class/block/${dev##*/}")" in */usb*/*) ;; *) stop "No USB ancestry";; esac
out=$mnt/PMV2
rw() { mount -o remount,rw "$dev" "$mnt" || stop "Cannot remount USB rw"; }
ro() { sync; mount -o remount,ro "$dev" "$mnt" || stop "USB remount ro failed"; }
rw
mkdir -p "$out/LOGS" || stop "USB write failed"
if [ "$step" != 0 ]; then
 for j in 1 2 3 4 5 6; do
  if [ "$j" -lt "$step" ]; then
   grep -q "^step=$j " "$out/STEP$j.OK" || stop "Incomplete prior step"
  else
   [ ! -e "$out/STEP$j.OK" ] || stop "Sequence conflict"
  fi
 done
fi
id=1
while [ -e "$out/LOGS/T$step-$id" ]; do id=$((id+1)); done
dest="$out/LOGS/T$step-$id"
mkdir "$dest" || stop "No log directory"
echo "Step $step / $how   $dest"
board=$(cat /sys/class/dmi/id/board_name)
bios=$(cat /sys/class/dmi/id/bios_version)
echo "$board / BIOS $bios"
onboard=0
[ "$board" = "PRIME B650M-R" ] && [ "$bios" = "4016" ] && onboard=1
[ "$onboard" = 1 ] || stop "Unexpected motherboard or BIOS"
echo "TEST $step / $how"
# Previous POST needs an observer. Timeout leaves it explicitly unclassified.
if [ "$step" -ge 2 ]; then
 prev=$((step-1))
 answer=UNKNOWN
 if [ ! -f "$out/RES$prev.TXT" ]; then
  echo "Previous Linux reset $prev: 1=direct POST, 2=hang / power off, 3=unsure."
  echo "Press one digit within 8 s. No key = UNKNOWN."
  key=
  read -r -t 8 -n 1 key
  case "$key" in 1) answer=DIRECT;; 2) answer=POWER_RECOVERY;; esac
  echo "step=$prev outcome=$answer next_boot=$(date -u +%FT%TZ)" >"$out/RES$prev.TXT" || stop "Cannot save response"
  echo "Recorded $answer"
 fi
fi
if [ "$step" = 7 ]; then
 ro
 echo "ALL SIX REQUESTS SAVED. P to power off, Enter for shell."
 read -r -n 1 key
 case "$key" in p|P) poweroff;; *) exec /bin/sh -i;; esac
 exit
fi
modprobe i2c-dev > /tmp/mod.txt 2>&1
modprobe i2c-piix4 >> /tmp/mod.txt 2>&1
sleep 1
{
 date -u
 uname -srmo
 cat /proc/cmdline
 echo "board=$board BIOS=$bios"
 head -n 1 /proc/uptime
 grep -m1 'model name' /proc/cpuinfo
 grep -E 'MemTotal|MemFree' /proc/meminfo
 cat /tmp/mod.txt
 i2cget -V
 i2cdetect -l
 cat /proc/modules
} > /tmp/SYSTEM.TXT 2>&1
bus=
for d in /sys/bus/i2c/devices/i2c-*; do
 [ -f "$d/name" ] || continue
 n=$(cat "$d/name")
 echo "$d $n $(readlink -f "$d")" >>/tmp/SYSTEM.TXT
 case "$n" in
  "SMBus PIIX4 adapter port 0 at 0b00"|"SMBus PIIX4 adapter at 0b00")
   if [ -n "$bus" ]; then bus=ambiguous; break; fi
   bus=${d##*-};;
 esac
done
chip=/sys/bus/pci/devices/0000:00:14.0
for f in vendor device revision; do echo "$f=$(cat "$chip/$f" 2>/dev/null)" >>/tmp/SYSTEM.TXT; done
getbyte() { timeout 3 i2cget -y "$bus" "$1" "$2" b 2>>/tmp/I2CERR.TXT; }
: >/tmp/I2CERR.TXT
: >/tmp/PMIC.TXT
dump() {
 echo "sample=$1 wall=$(date -u +%FT%TZ) uptime=$(cut -d' ' -f1 /proc/uptime)"
 for a in 0x48 0x4a; do
  echo "PMIC $a"
  rev=$(getbyte "$a" 0x3b)
  lo=$(getbyte "$a" 0x3c)
  hi=$(getbyte "$a" 0x3d)
  echo "R3B=$rev R3C=$lo R3D=$hi"
  if [ "$rev:$lo:$hi" != 0x02:0x8f:0x61 ]; then echo "ID unavailable or mismatch; skipped";continue;fi
  for r in 08 09 0a 0b 04 05 06 07 10 15 20 21 22 25 26 27 28 2f 30 31 32 33 39 3a; do
   x=$(getbyte "$a" "0x$r") || x=ERROR
   echo "R$r=$x"
  done
 done
}
probe=0
case "$bus" in ''|*[!0-9]*) ;; *)
 if [ "$onboard" = 1 ] && [ "$(cat "$chip/vendor" 2>/dev/null)" = 0x1022 ] && [ "$(cat "$chip/device" 2>/dev/null)" = 0x790b ] && [ -c "/dev/i2c-$bus" ]; then probe=1;fi;;
esac
if [ "$probe" = 1 ]; then
 echo "AMD SMBus i2c-$bus, byte reads only"
 dump START >>/tmp/PMIC.TXT
 grep -E 'PMIC|R3B|R08=|R0a=|skipped' /tmp/PMIC.TXT
else
 echo "No verified AMD SMBus at 0b00; PMIC not read" | tee /tmp/PMIC.TXT
fi
{
 for p in /sys/devices/system/cpu/online /sys/devices/system/cpu/cpuidle/current_driver /sys/module/pcie_aspm/parameters/policy /sys/devices/system/cpu/cpu0/cpuidle/state*/name; do
  echo "$p=$(cat "$p" 2>/dev/null || echo unavailable)"
 done
 if [ -d /sys/module/nouveau ]; then echo nouveau=loaded; else echo nouveau=absent; fi
} >> /tmp/SYSTEM.TXT
save_logs() {
 dmesg > /tmp/KERNEL.TXT
 for f in SYSTEM.TXT PMIC.TXT I2CERR.TXT KERNEL.TXT;do
  cp "/tmp/$f" "$dest/$f" && cmp "/tmp/$f" "$dest/$f" || stop "Cannot verify $f"
 done
 sync
}
save_logs
echo "Logs saved on USB."
echo "Linux reset $step/6 ($how) in 8 s. Press any key to PAUSE."
key=
read -r -t 8 -n 1 key && { ro; echo "Paused. P + Enter to power off, Enter for shell."; read -r key; case "$key" in P|p) poweroff;; *) exec /bin/sh -i;; esac; exit; }
if [ "$probe" = 1 ]; then dump BEFORE_REBOOT >>/tmp/PMIC.TXT;fi
save_logs
echo "step=$step request=$how time=$(date -u +%FT%TZ) folder=T$step-$id" >/tmp/mark
cp /tmp/mark "$out/MARK.TMP" && cmp /tmp/mark "$out/MARK.TMP" && mv "$out/MARK.TMP" "$out/STEP$step.OK" || stop "Cannot save state"
ro
echo "REQUEST Linux reboot $step: $how. Boot this USB again."
reboot


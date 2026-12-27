#!/vendor/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright The bb2droid Authors
# Q10: the headset jack's modules, before Android starts (it looks for the switch "h2w" only then),
# and the NFC chip's bus with the two pins the NFC HAL uses (73 reset, 106 data waiting).
# If the phone stopped while they were being loaded they are left out from then on;
# "rm /data/vendor/q10/trying-early" (as root) allows them again.
D=/data/vendor/q10; M=/vendor/lib/modules
mkdir -p $D
[ -e $D/trying-early ] && { log -t q10-modules "headset, NFC: not loaded: the last try did not end"; exit 0; }
touch $D/trying-early; sync
for m in q10_hsbus q10_spark q10_nfcbus; do
	[ -f $M/$m.ko ] || continue
	grep -q "^$m " /proc/modules && continue
	insmod $M/$m.ko && log -t q10-modules "$m loaded" || log -t q10-modules "$m not loaded"
done
# ueventd makes the device file a moment after the module is in
n=0; while [ ! -e /dev/i2c-8 ] && [ $n -lt 30 ] && grep -q "^q10_nfcbus " /proc/modules; do sleep 0.1; n=$((n+1)); done
if [ -e /dev/i2c-8 ]; then
	for g in 73 106; do [ -d /sys/class/gpio/gpio$g ] || echo $g > /sys/class/gpio/export; done
	chown nfc:nfc /dev/i2c-8 /sys/class/gpio/gpio73/value /sys/class/gpio/gpio73/direction /sys/class/gpio/gpio106/value /sys/class/gpio/gpio106/edge
	chmod 0660 /dev/i2c-8
fi
sync

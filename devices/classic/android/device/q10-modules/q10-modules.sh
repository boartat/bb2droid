#!/vendor/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright The bb2droid Authors
# Q10: loads the driver modules after the start. If the phone stopped while they were being loaded, they are
# left out from then on; "rm /data/vendor/q10/trying" (as root) allows them again.
D=/data/vendor/q10; M=/vendor/lib/modules
mkdir -p $D
[ -e $D/trying ] && { log -t q10-modules "not loaded: the last try did not end"; exit 0; }
touch $D/trying; sync
for m in q10_cambus q10_m9mo q10_cam; do
	[ -f $M/$m.ko ] || continue
	grep -q "^$m " /proc/modules && continue
	insmod $M/$m.ko && log -t q10-modules "$m loaded" || log -t q10-modules "$m not loaded"
done
sleep 2
chown system:camera /dev/video0 /dev/video1; chmod 0660 /dev/video0 /dev/video1
setprop ctl.restart vendor.camera-provider-2-4
sleep 10
rm -f $D/trying; sync

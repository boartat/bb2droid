<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright The bb2droid Authors -->

# Naples for developers: driver, images, installing by hand

[한국어](naples-manual.ko.md) · **[New to this? The beginner's guide](naples-install.md)**

This page is for people at home with a command line and SSH. It also says how to install from the images
[when the installer does not work](#when-the-installer-does-not-work).

A release holds **only the Android images and the installer**. For everything else, follow the official page of each tool.
This page says what to read and in which order. Where it differs from an official page, the official page is right.

| Order | What | Read | By hand? |
|---|---|---|---|
| 1 | Root the phone | [AutoRoot V4](https://bb10.root.sx/blog/autoroot-v4) (official) | Yes |
| 2 | Graphics driver | [The repository that has it](https://github.com/AdrianDC/proprietary_vendor_sony) · [Graphics driver](#graphics-driver) below | Automatic; by hand only when that fails |
| 3 | Install | [Installation guide](naples-install.md) | Yes |
| 4 | Join the images | [Joining the images](#joining-the-images) below | No, the phone does it |

## Graphics driver

It is Qualcomm's driver for the Adreno 225. It belongs to others and no permission to pass it on was found, so **it is
neither in this repository nor in a release.** Whether you may download and use it is for you to decide.

**Normally there is nothing to do.** `Install Naples` downloads ten files from the repository below, checks their size and
SHA-256, and puts them into a copy of the images on your computer.

If it cannot download them (a computer without internet, for example):

1. Get the ten files of the table: open the link and choose "Download raw file". Take **the version the link names**.
2. Put them all, with their names unchanged, into this folder. Make it if it is not there.
   - Windows: `C:\Users\<your name>\.config\bb2droid\cache\gpu-driver`
   - Mac: `.config/bb2droid/cache/gpu-driver` in your home folder
3. Open the installer again. When all ten match, it uses them and downloads nothing. A file that does not match is not
   used, and the installer tries to download it.

| File | Size (bytes) | SHA-256 | Source |
|---|---|---|---|
| `libEGL_adreno.so` | 153,724 | `67c2403531305cbcae9992c3ea7b347c33a4254c48c14c3b2d09631f75e4728d` | [open](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/egl/libEGL_adreno.so) |
| `libGLESv2_adreno.so` | 1,009,168 | `e517b3cfb189c504caf6d66f04ffe22808d7f756f302fc7c757dbb2d5ff707a0` | [open](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/egl/libGLESv2_adreno.so) |
| `libGLESv1_CM_adreno.so` | 202,132 | `ccf713b8608fbe82174102ab5354323cb3b34f13ca009551bbb8929c65bc282f` | [open](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/egl/libGLESv1_CM_adreno.so) |
| `eglsubAndroid.so` | 38,128 | `f5fafdd1d7ba712d321083accd90ded4e0889f59758a934a9e191ff0d7984873` | [open](https://github.com/AdrianDC/proprietary_vendor_sony/blob/9f5a81ba2ec1a3f95e5869678ee7ea0fedbc794a/blue-common/proprietary/vendor/lib/egl/eglsubAndroid.so) |
| `libq3dtools_adreno.so` | 558,712 | `079a0360cfd1dbbdb7946acba008208befdc6d86311fd32c5daeb03b8fcb5cbc` | [open](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/egl/libq3dtools_adreno.so) |
| `libGLESv2S3D_adreno.so` | 66,756 | `eba2b41d2205fcb5a793eac20e7237dac0efab64e721bcae0897e95b308c740d` | [open](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/egl/libGLESv2S3D_adreno.so) |
| `libgsl.so` | 63,060 | `33c4dc4fe91785091df6ad5ba35aae923ddc5d79463facedcb54d42dbfe051bb` | [open](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/libgsl.so) |
| `libadreno_utils.so` | 5,252 | `ee7ff1371b107ffb3031c566ee61e87e4a1feadc4949fae05bb2979c388d0461` | [open](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/libadreno_utils.so) |
| `libsc-a2xx.so` | 1,555,644 | `7651483b696c22396f3886e1c10c61549c278017b3fd83046ba9f8a33b1e3847` | [open](https://github.com/AdrianDC/proprietary_vendor_sony/blob/d982f4e25dee89e48dd6f3f1705a970b2c084107/blue-common/proprietary/vendor/lib/libsc-a2xx.so) |
| `libstlport.so` | 243,260 | `977a9eb08e014b6c67f8f79778e81ff2a6705c8397ac6290faf21bc67739e119` | [open](https://github.com/AdrianDC/proprietary_vendor_sony/blob/9f5a81ba2ec1a3f95e5869678ee7ea0fedbc794a/blue-common/proprietary/vendor/lib/libstlport.so) |

To see a file's SHA-256: `certutil -hashfile <file> SHA256` on Windows, `shasum -a 256 <file>` on a Mac.

## Joining the images

BB10 can store a large file in several separate ranges of the internal storage. One continuous range is an **extent**, and a file
spread over many of them is **fragmented**. The number of extents differs from phone to phone.
**You do not have to join anything.** It happens by itself:

1. The installer makes the five image files in `/var/bb2droid/emmc` on the phone.
2. [`emmc-map`](../bb10/emmc-map/README.md) on the phone lists where each extent is, and the installer puts that map into the
   boot file.
3. When Android starts, `q20-emmc-init` reads the map and joins the extents into one disk each with Linux's
   [dm-linear](https://docs.kernel.org/admin-guide/device-mapper/linear.html) (official documentation). No file is moved or
   written again.

| Naples version | Extents it can take (five files together) |
|---|---|
| up to 0.2.1 | 256. With more, the installation stops or Android does not start |
| 0.2.2 on | 8,192, of which 4,096 for the files Android writes (userdata, marker) |

The number is in the log of the installation: `The image files lie in 1682 pieces of the internal storage.` (`pieces` are extents). The log is in
`.config/bb2droid/logs` in your home folder, and its name begins with `easy-`. Over the limit, the installer stops before the
images are sent and says why.

Two Q10s are known so far:

| Q10 | Extents | Result |
|---|---|---|
| Tested phone, first installation (2026-12-28) | 93 | Android started |
| Tested phone, 0.2.2 and 0.2.3 (2026-12-31) | 78 | Android started |
| Reported phone, rooted and hardly used, 0.2.1 (2026-12-30) | 1,682 | Installation refused, over the limit of 256 |

1,682 and 8,192 extents passed on a computer with the real `q20-emmc-init` and device mapper, so we expect 0.2.2 and later to
install on the reported phone. **It has not been confirmed on a phone with that many extents.** Why that phone was so fragmented is
not known. It had hardly been used, so running the autoloader again may not lower the number, and it erases the phone: install 0.2.2
or later instead.

## When the installer does not work

The further down, the more you do yourself. If A works, you do not need B and C. The commands are for zsh on a Mac, run **in the
unzipped folder of the installation zip (`Naples-0.2.3-Q10.zip`)**. `Naples-0.2.3-Q10-images.zip` holds only the images. The tools
that go on the phone (`emmc-map`, `handoff-loader`, `boot-chooser.sh` and others) and the scripts are in the installation zip, so
take that one too. The images in both are the same files.

| Way | When | What was checked |
|---|---|---|
| A. Install from the command line | The installer's window does not open, or stops | It is what the window does inside |
| B. Put the driver in yourself | It stops at the driver, or you change the images | On a computer: the result has the same SHA-256 as the installer's |
| C. Install step by step over SSH | The installer cannot get past a step on the phone | **The order is taken from the code. It was not done by hand on a phone** |

Look first where it stopped: the log is the file in `~/.config/bb2droid/logs/` whose name begins with `easy-`.

### A. From the command line

The window is a simple front for `installer/bb2droid go --storage emmc --flavour dev`. But `go` does not put the driver into the
vendor image, so make a release folder with the driver first.

```sh
python3 - <<'EOF'
import os, sys
sys.path.insert(0, 'installer')
from lib import easy
cache = os.path.expanduser('~/.config/bb2droid/cache')
print(easy.with_driver('release', cache, print, lambda: None))
EOF
```

Put the folder of the last line into `R`. `--dry-run` changes nothing on the phone.

```sh
R=~/.config/bb2droid/cache/with-driver/87e939910779e534
python3 installer/bb2droid status --ssh-key ~/Downloads/id_rsa4x
python3 installer/bb2droid go --release $R --storage emmc --flavour dev --ssh-key ~/Downloads/id_rsa4x --dry-run
python3 installer/bb2droid go --release $R --storage emmc --flavour dev --ssh-key ~/Downloads/id_rsa4x --show-phone-output
```

| What happens | Option |
|---|---|
| An interrupted run left its lock | `--break-lock` |
| It stops at the Boot Chooser app | `--without-app`: a dialog at every start of BB10 takes the app's place |
| Battery or free space cannot be read | `--skip-check battery`, `--skip-check space` |
| SSH works only as `devuser` of Development Mode, not as root | In `~/.config/bb2droid/config`: `ssh_key=…`, `login_user=devuser`, `root_helper=/base/bin/__root` |
| You reach the phone in another way | `BB2DROID_SSH`: a program that takes one command and runs it in the phone's root shell |

### B. Put the graphics driver into the image

Where the driver belongs, the published `vendor-emmc.img` has blocks of 4,096 bytes with a mark
(`NAPLES-GPU-PLACE <file> <block number>`). Replacing them with the real contents is all there is to it; nothing has to mount or
change ext4. Get the ten files under [Graphics driver](#graphics-driver) into one folder, then:

```sh
cat > fill-driver.py <<'EOF'
import shutil, sys
sys.path.insert(0, 'installer')
from lib import driverplaces, gpudriver
source, target, folder = sys.argv[1:]
driver = {entry[5]: data for entry, data in gpudriver.from_folder(folder)}
shutil.copyfile(source, target)
driverplaces.fill(target, driverplaces.find_places(target), driver)
EOF
python3 fill-driver.py release/vendor-emmc.img vendor-gpu.img ~/.config/bb2droid/cache/gpu-driver
shasum -a 256 vendor-gpu.img
```

For 0.2.3 it must say `65a27cb93855f8e7a357f80550fa972216a69ea1ef76a430abd822e7cf39dfc7`. `vendor.img`, for a microSD card, works the
same way.

### C. Step by step over SSH

> This order was not done by hand on a phone. Each step checks what it needs and answers `result=ok` or `result=fail why=…`.
> **After a `fail`, do not go on.** If you change the commands and write to `/dev/emmc`, the phone may not start again; the scripts
> below write to regular files only. This is for a phone without Naples. On a phone that has it, `emmc zero userdata`
> **erases the apps and files in Android.**

Connect the phone with Development Mode on and unlocked. Its shell is a ksh without `printf`, `head` and `find`, so the scripts are
sent on standard input. These functions use the installer's own SSH options and calls.

```sh
KEY=~/Downloads/id_rsa4x
SH="ssh -i $KEY -o IdentitiesOnly=yes -o BindAddress=169.254.0.2 -o HostKeyAlgorithms=ssh-rsa
 -o PubkeyAcceptedKeyTypes=ssh-rsa -o KexAlgorithms=diffie-hellman-group14-sha1
 -o Ciphers=aes128-ctr -o MACs=hmac-sha1 root@169.254.0.1"
P=installer/phone; STG=/var/addons/bb2droid/stage
step() { cat $P/common.sh $P/step.sh | $=SH sh -s "$@"; }
fw()   { cat $P/common.sh $P/firmware.sh | $=SH sh -s "$@"; }
emmc() { $=SH sh $STG/emmc.sh "$@"; }
put()  { $=SH "umask 077; cat > $STG/$2 && cksum < $STG/$2" < "$1"; }
sha()  { shasum -a 256 "$1" | cut -d' ' -f1; }
writer() { step stage; cat $P/common.sh $P/emmc.sh > emmc.sh; put emmc.sh emmc.sh; step trust-stage emmc.sh; }
```

| Step | What | Commands |
|---|---|---|
| 1 | Lock and prepare | `step lock` → `step prepare 0.2.3-naples dev` |
| 2 | Place the tools | `step stage` → `put` the nine tools, `settings.example` and `manifest` → `step pre-files name=sha256 …` → `$=SH sh -s install < bb10/boot-chooser/device-install.sh` → `step done-files name=sha256 …` → `step marker-key` |
| 3 | Sticky bit | `step sticky-check` → `step sticky` when needed |
| 4 | Make the five files | `writer` → `step emmc-begin <system sha256> <vendor sha256> 4294967296` → `emmc create system 3221225472`, `vendor 268435456`, `userdata 4294967296`, `firmware 3145728`, `marker 1048576` |
| 5 | Send the images | `send system release/system.img 3072` → `send vendor vendor-gpu.img 256` → `emmc marker write` → `emmc zero userdata 0 1` → `step emmc-done <system> <vendor> 4294967296 none` |
| 6 | Wi-Fi and Bluetooth files | `writer` → `fw compose …` (below) → `step fw-begin <header> <area>` → `emmc area <area>` → `step fw-done <header> <area>` |
| 7 | Extent map | `writer` → `emmc map` → `$=SH cat $STG/emmc.map > emmc.map` → `step emmc-done <system> <vendor> 4294967296 <sha256 of the map>` |
| 8 | Boot file | Fill in the map (below) → `step stage` → `put` `boot.bundle`, `emmc.map` and `manifest` → `step pre-files …` → `$=SH sh -s bundle < bb10/boot-chooser/device-install.sh` → `step done-files …` → `step storage emmc` |
| 9 | Boot Chooser app | `step stage` → `put` `boot-chooser.bar` and `manifest` → `$=SH sh -s app < bb10/boot-chooser/device-install.sh` → `step app-record` |
| 10 | Finish | `step finish` → `step chooser-check` → `step unlock` |
| 11 | Rehearsal | `step chooser-go` → repeat `step chooser-state` until `last=rehearsal-ok` (about 8 minutes) |
| 12 | Start Android | `step arm` → `step auto` → `step chooser-go` |

- The nine tools of step 2, all in `release/`: `sha256-file`, `boot-chooser.sh`, `start.sh`, `handoff-loader`, `pmem-object`,
  `tzwdt-state`, `physmem-read`, `emmc-map`, `emmc-update`.
- `manifest` has one line `name=sha256:bytes` for each file. In step 2 add `sha256-file.cksum=<cksum>:<bytes>`; in step 9 add
  `app.dname=…` and `app.pkgid=…` with the values in `release.json`.
- `<system>` and `<vendor>` are the SHA-256 of the images you send; for vendor, of the file with the driver in it.

In step 5 the images go in runs of 64 MiB, and the phone reads each back and compares its SHA-256. After an interruption, go on with
that run.

```sh
send() {  # send system release/system.img 3072
  for first in $(seq 0 64 $(($3 - 1))); do
    dd if="$2" of=run.bin bs=1048576 skip=$first count=64 2> /dev/null
    emmc put $1 $first 64 $(sha run.bin) < run.bin || return 1
  done
}
```

The files of step 6 are copied inside the phone and never reach the computer. You pass the list of allowed SHA-256 values. The driver
is in vendor already and is not added here. Use the `header=` and `area=` of the answer in the next commands.

```sh
PINS=$(python3 -c "import sys; sys.path.insert(0, 'installer'); from lib import profile; print(' '.join(profile.radio_pins()))")
fw compose $=PINS
```

For step 8, this puts the map into the empty slot of the boot file and computes the checksums of the ramdisk and of the whole again.

```sh
python3 - <<'EOF'
import sys
sys.path.insert(0, 'installer')
from lib import emmc
bundle, text = open('release/boot-emmc.bundle', 'rb').read(), open('emmc.map', 'rb').read()
open('boot.bundle', 'wb').write(emmc.fill_slot(bundle, text))
EOF
```

To repeat a step or go back to the beginning, use `python3 installer/bb2droid uninstall`: it removes only what the `manifest` on the
phone lists.

### Where to look in the code

| What | File |
|---|---|
| The whole order (`run`, `step_…`) | [installer/lib/install.py](../installer/lib/install.py) |
| Rehearsal and start | [installer/lib/go.py](../installer/lib/go.py) |
| Writing the image files (phone) | [installer/phone/emmc.sh](../installer/phone/emmc.sh) |
| The single steps (phone) | [installer/phone/step.sh](../installer/phone/step.sh), [firmware.sh](../installer/phone/firmware.sh) |
| The places of the driver | [installer/lib/driverplaces.py](../installer/lib/driverplaces.py), [gpudriver.py](../installer/lib/gpudriver.py) |
| The slot for the map | [installer/lib/emmc.py](../installer/lib/emmc.py) |
| Building from source | [docs/building.md](building.md) |

## Installing

Follow the [installation guide](naples-install.md) from step 1. From a terminal, in the unzipped folder:

| What | Mac | Windows |
|---|---|---|
| Only look at the phone (changes nothing) | `python3 installer/bb2droid status` | `py -3 installer\bb2droid status` |
| Remove | `python3 installer/bb2droid uninstall` | `py -3 installer\bb2droid uninstall` |

All options: `--help` and [installer/README.md](../installer/README.md).

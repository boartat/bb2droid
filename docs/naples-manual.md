<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright The bb2droid Authors -->

# Driver, joining the images, installing: the parts one by one

[한국어](naples-manual.ko.md) · [Installation guide](naples-install.md)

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

BB10 stores a large file in several pieces, and how many differs from phone to phone: 93 on one Q10, 1,682 on another.
**You do not have to join anything.** It happens by itself:

1. The installer makes the five image files in `/var/bb2droid/emmc` on the phone.
2. [`emmc-map`](../bb10/emmc-map/README.md) on the phone lists where each piece is, and the installer puts that map into the
   boot file.
3. When Android starts, `q20-emmc-init` reads the map and joins the pieces into one disk each with Linux's
   [dm-linear](https://docs.kernel.org/admin-guide/device-mapper/linear.html) (official documentation). No file is moved or
   written again.

| Naples version | Pieces it can take |
|---|---|
| up to 0.2.1 | 256. With more, the installation stops or Android does not start |
| the next one on | 8,192, of which 4,096 for the files Android writes (userdata, marker) |

The number is in the log of the installation: `The image files lie in 1682 pieces of the internal storage.` The log is in
`.config/bb2droid/logs` in your home folder, and its name begins with `easy-`. Over the limit, the installer stops before the images are sent and says why. 1,682 and 8,192 pieces were tested on a computer; **a phone with that many has not
been tried yet.**

## Installing

Follow the [installation guide](naples-install.md) from step 1. From a terminal, in the unzipped folder:

| What | Mac | Windows |
|---|---|---|
| Only look at the phone (changes nothing) | `python3 installer/bb2droid status` | `py -3 installer\bb2droid status` |
| Remove | `python3 installer/bb2droid uninstall` | `py -3 installer\bb2droid uninstall` |

All options: `--help` and [installer/README.md](../installer/README.md).

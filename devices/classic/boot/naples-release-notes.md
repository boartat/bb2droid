<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright The bb2droid Authors -->
# Naples 0.2.0: Android 12L for the BlackBerry Q10 (unofficial)

**[한국어 설치 설명서](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-install.ko.md)** · **[Installation guide](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-install.md)**

LineageOS 19.1 for the BlackBerry Q10 (SQN100-3, BB10 10.3.3.3216), next to BB10 on the internal storage. An early
version, tried on **one phone**.

**Do not rely on it for emergency calls.** Calls, SMS and mobile data were never tried with a SIM card.

## Install

You need a Q10 rooted with AutoRoot, about 9 GB free on the phone, and a Mac or a Windows computer. No SD card. Unzip all
of `Naples-0.2.0-Q10.zip`, connect and unlock the phone, open `Install Naples` and follow the window. **Rooting may erase
the phone: back up first.** The Windows starter was never run on Windows.

## State of the hardware

| Part | State |
|---|---|
| Display, GPU, two cores, touch | Works |
| Keyboard, keyboard light, all side keys | Works |
| Speaker, earpiece, microphone | Works |
| Wi-Fi, Bluetooth | Works |
| Rear and front camera, photo and video | Works |
| Sensors, vibration, LED | Works |
| Battery level, charging | Works |
| Calls, SMS, mobile data | Radio starts, not tried with a SIM |
| NFC | Works for reading, tried with one card. Writing a tag and card payment not tried |
| Headset jack | Works: stereo sound and the headset's microphone. The button on the cable was not checked |
| GPS | Works; the first position took 9 minutes at a window. Turn on Location Services in BB10 first |
| VoLTE | Missing |
| Deep sleep | Missing: standby uses more battery |
| SELinux | Permissive: it records and does not block |

## Based on

- [LineageOS](https://lineageos.org) 19.1
- [bb2droid](https://github.com/meowingwhitey/bb2droid) by meowingwhitey, for the BlackBerry Classic
- The installation on the internal storage from [giannoccarol's fork](https://github.com/giannoccarol/bb2droid)

What is new for the Q10: https://github.com/boartat/bb2droid/blob/naples-q10/docs/q10-port.md. The work was done with a lot of help from an AI coding assistant.

Thanks as well to AutoRoot and bb10mt ([bb10.root.sx](https://bb10.root.sx)) with He11kern for root access, LineageOS-UL,
followmsi, AdrianDC, simoneluconi (GalaxyCameraRevived), stanw47, BBAndroids, balika011 and Guizmox. The whole list:
[credits](https://github.com/boartat/bb2droid/blob/naples-q10/README.md#credits--acknowledgements). None of them made or
approved Naples.

## Not in the download

The installer fetches the Adreno graphics driver from a public source and checks it. The phone copies its own Wi-Fi and
Bluetooth files. Neither may be passed on here.

## Disclaimer

Free, "as is", without any warranty. As far as the law allows, the authors and contributors are not liable for a broken
phone, lost data, charges or any other damage. Not connected with or approved by LineageOS, BlackBerry, Google or
Qualcomm. Full text: [English](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-install.md#disclaimer), [한국어](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-install.ko.md#면책사항).

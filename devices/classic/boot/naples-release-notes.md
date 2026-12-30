<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright The bb2droid Authors -->
# Naples 0.2.2: Android 12L for the BlackBerry Q10 (unofficial)

**[한국어 설치 설명서](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-install.ko.md)** · **[Installation guide](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-install.md)**

LineageOS 19.1 for the BlackBerry Q10 (SQN100-3, BB10 10.3.3.3216), next to BB10 on the internal storage. An early
version, tried on **one phone**.

**Do not rely on it for emergency calls.** Calls, SMS and mobile data were never tried with a SIM card.

## New in 0.2.2

- **Phones whose storage is cut into many pieces.** BB10 stores the image files in pieces, and how many differs from phone
  to phone. 0.2.1 took 256; one reported Q10 had 1,682 and could not be installed. 0.2.2 takes 8,192.
- **An installation that ended well, but Android did not start.** This could happen with about 257 to 398 pieces. Fixed.
- **The pieces are counted first.** If there are too many, the installer says so before it sends the images.
- **A guide for the parts:** [English](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-manual.md),
  [한국어](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-manual.ko.md). Where the graphics driver comes
  from, how the pieces are joined, and the official pages to follow.

The Android system itself is the one of 0.2.1.

**How it was tried:** this zip was installed from a Mac on one Q10 without an earlier Naples on it, and Android started. That
phone had 78 pieces. 1,682 and 8,192 pieces were tried on a computer only, **not yet on a phone**. An update from 0.2.1 was not
tried on a phone.

**Known problems**

- **The screen can be darker in Android than in BB10**, seen on the tested phone. The cause is not found yet. Pull the
  brightness slider to the end and turn adaptive brightness off.
- "System UI isn't responding" can appear now and then. The cause is not found yet.

**Update from an earlier version:** run `Install Naples` of this version. Your Android data stays. Back up what matters first.

## New in 0.2.1

<table>
<tr>
<td><img src="https://raw.githubusercontent.com/boartat/bb2droid/naples-q10/docs/images/naples-021-recent-apps.gif" width="230" alt="Naples 0.2.1: recent apps"></td>
<td><img src="https://raw.githubusercontent.com/boartat/bb2droid/naples-q10/docs/images/naples-021-quick-settings.gif" width="230" alt="Naples 0.2.1: quick settings"></td>
<td><img src="https://raw.githubusercontent.com/boartat/bb2droid/naples-q10/docs/images/naples-021-power-menu.gif" width="230" alt="Naples 0.2.1: power menu"></td>
</tr>
<tr>
<td align="center">Recent apps keep their size<br>최근 앱 넘기기</td>
<td align="center">Quick settings fold cleanly<br>빠른 설정 접기</td>
<td align="center">Power menu that fits<br>화면에 맞춘 전원 메뉴</td>
</tr>
<tr>
<td><img src="https://raw.githubusercontent.com/boartat/bb2droid/naples-q10/docs/images/naples-021-lock-screen.jpg" width="230" alt="Naples 0.2.1: lock screen"></td>
<td><img src="https://raw.githubusercontent.com/boartat/bb2droid/naples-q10/docs/images/naples-021-gesture-settings.jpg" width="230" alt="Naples 0.2.1: gesture settings"></td>
<td><img src="https://raw.githubusercontent.com/boartat/bb2droid/naples-q10/docs/images/naples-021-headset-icon.jpg" width="230" alt="Naples 0.2.1: headset icon in the status bar"></td>
</tr>
<tr>
<td align="center">Lock icon beside the clock<br>시계 옆 자물쇠</td>
<td align="center">Gesture bar size can be set<br>내비게이션 바 크기 조절</td>
<td align="center">Headset icon in the status bar<br>상단바 이어폰 아이콘</td>
</tr>
</table>

Recorded on the phone itself. These screen changes were made in this project for the square display of the Q10.

- **Smoother screen.** The graphics chip runs at 400 MHz instead of 192 MHz and still rests when nothing moves. Pulling
  the shade down took 34 ms per frame instead of 48 ms on the tested phone. It is faster, not perfectly smooth.
- **Charger.** Plugging in and pulling out is noticed in about half a second (a second with the screen off), before up to
  a minute.
- **Recent apps.** Cards no longer shrink in a fast swipe, a swipe passes one or two cards, tilting the phone does not
  turn them, and the picture of the next card is read ahead.
- **Lock screen.** A quarter of the screen is enough for the unlock swipe. The lock icon is beside the clock and no longer
  under the notifications.
- **Status bar, power menu, volume.** Larger status bar icons, a power menu that fits the square screen, a headset icon in
  the status bar and the volume panel while a wired headset is in, and no "On" left in the quick settings when they fold.
- **Settings.** The size of the gesture bar, the length of the unlock swipe and the back gesture can be set.

## Install

You need a Q10 rooted with AutoRoot, about 9 GB free on the phone, and a Mac or a Windows computer. No SD card. Unzip all
of `Naples-0.2.2-Q10.zip`, connect and unlock the phone, open `Install Naples` and follow the window. **Rooting may erase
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

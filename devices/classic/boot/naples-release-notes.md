<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright The bb2droid Authors -->
# Naples 0.2.3: Android 12L for the BlackBerry Q10 (unofficial)

> **0.2.3이 사실상 최종본입니다. 이 프로젝트는 기술 실증이 목표였기 때문에 추가 업데이트는 하지 않을 예정입니다.**
>
> **작성자는 다른 프로젝트로 넘어갈 예정이지만, 기여는 계속 받습니다. 기여하고 싶으신 분은 언제든지
> [이슈](https://github.com/boartat/bb2droid/issues)로 연락해 주세요.**

> **0.2.3 is, in effect, the final version. The goal of this project was to show that it can be done, so no further updates are
> planned.**
>
> **The author is moving on to other projects, but contributions are still welcome. If you would like to contribute, get in
> touch at any time: [open an issue](https://github.com/boartat/bb2droid/issues).**

**초보자용: [설치 설명서](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-install.ko.md)** · **개발자용: [드라이버 합치기, 수동 설치](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-manual.ko.md)**

**Beginners: [installation guide](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-install.md)** · **Developers: [driver, installing by hand](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-manual.md)**

LineageOS 19.1 for the BlackBerry Q10 (SQN100-3, BB10 10.3.3.3216), next to BB10 on the internal storage. An early
version, tried on **one phone**.

**New to this? Install it with the help of an AI.** The original bb2droid was written with an LLM too, and we recommend one for
the installation. The [guide](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-install.md) has a text to paste
and every step in detail.

**처음이라면 AI(LLM)의 도움을 받아 설치하는 것을 권합니다.** 바탕이 된 bb2droid 원본도 LLM으로 만든 프로젝트입니다. AI에게 붙여 넣을 글과
자세한 순서는 [설치 설명서](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-install.ko.md)에 있습니다.

**Which file?**

| File | For |
|---|---|
| `Naples-0.2.3-Q10.zip` | **Installing. This one is enough:** the Android images and the installer. 설치용입니다. **이 파일 하나만 받으면 됩니다.** |
| `Naples-0.2.3-Q10-images.zip` | The images alone, for those who want to study or change them. The graphics driver is not in them. 이미지만 따로 묶은 파일입니다. 그래픽 드라이버는 없습니다. |

**Do not rely on it for emergency calls.** Calls, SMS and mobile data were never tried with a SIM card.

## New in 0.2.3

- **The status bar and the home gesture work right after the first setup.** In 0.2.1 and 0.2.2 the setup app could crash at its
  last step, start again and keep both locked: the shade did not come down and the swipe up did nothing. Fixed.

Nothing else in the Android system changed.

**Also in this version, since 0.2.2: phones with fragmented storage.** BB10 can store a file in many separate ranges of the internal
storage. Such a range is called an **extent**, and a file in many of them is **fragmented**. The limit for the five image files
together went from 256 extents to **8,192**.

| Q10 | Extents | Result |
|---|---|---|
| Tested phone, first installation (2026-12-28) | 93 | Android started |
| Tested phone, 0.2.2 and 0.2.3 (2026-12-31) | 78 | Android started |
| Reported phone, rooted and hardly used, 0.2.1 | 1,682 | Installation refused, over the limit of 256 |
| Computer test with the real start program, since 0.2.2 | 1,682 and 8,192 | Passed |

We expect 0.2.2 and later to install on the reported phone, but **this has not been confirmed on a phone with that many extents**.
There is no need to run the autoloader again because of this: it erases the phone, and a freshly loaded phone can be fragmented too.

**Before you install:** the computer reaches the phone with SSH, on **port 22** of `169.254.0.1`. Turn on Development Mode, keep the
phone unlocked with its screen on, and do not let a firewall or a VPN block that port.

**첫 설정 뒤에 상단바와 홈 제스처가 바로 됩니다.** 0.2.1과 0.2.2에서는 첫 설정 앱이 마지막 단계에서 멈췄다가 다시 켜지면서 둘 다 잠가
두는 일이 있었습니다. 0.2.1이나 0.2.2에서 이 문제가 있으면 폰을 한 번 재시작하면 풀립니다.

**저장 공간이 단편화(fragmentation)된 폰에도 설치할 수 있습니다(0.2.2부터).** BB10은 파일 하나를 내장 저장소의 여러 구간에 나누어 저장할 수
있습니다. 이 연속된 구간 하나를 **익스텐트(extent)**라고 합니다. 이미지 파일 5개를 합친 한도가 256개에서 **8,192개**로 늘었습니다.

| Q10 | 익스텐트 수 | 결과 |
|---|---|---|
| 시험한 폰, 첫 설치 (2026-12-28) | 93개 | 안드로이드 켜짐 |
| 시험한 폰, 0.2.2와 0.2.3 (2026-12-31) | 78개 | 안드로이드 켜짐 |
| 제보된 폰, 루팅 후 거의 쓰지 않음, 0.2.1 | 1,682개 | 한도 256개를 넘어 설치 거부 |
| 컴퓨터에서 실제 부팅 프로그램으로 시험, 0.2.2부터 | 1,682개, 8,192개 | 통과 |

제보된 폰도 0.2.2 이상에서는 설치될 것으로 봅니다. 다만 **익스텐트가 그렇게 많은 실제 폰에서는 아직 확인하지 못했습니다.** 이 문제 때문에
오토로더(autoloader)로 폰을 다시 밀 필요는 없습니다. 자료가 모두 지워지고, 새로 민 폰도 단편화되어 있을 수 있어 해결된다는 보장이 없습니다.

**설치하기 전에:** 컴퓨터는 폰의 `169.254.0.1` **포트 22번**에 SSH로 접속합니다. 개발자 모드(Development Mode)를 켜고, 잠금을 풀고, 화면을 켜 둡니다.
방화벽이나 VPN이 22번을 막지 않아야 합니다.

**How it was tried:** these images were installed from a Mac on one Q10, with Android's data erased. The first start stayed at the
Naples picture (see below). After a restart Android came up, the first setup ended without a crash, and the status bar and the
home gesture were not locked. An update from 0.2.2 that keeps the data was not tried on a phone.

**Known problems**

- **Android can be darker than BB10.** Android cannot be brighter than BB10 was at the moment of the switch. Set BB10 to its
  brightest before the switch, then pull the brightness slider in Android to the end. If it is still dark, restart and switch
  again.
  안드로이드 화면이 어두우면 BB10 밝기를 최대로 한 상태에서 안드로이드로 넘어가 보세요.
- **A start can stop at the Naples picture.** Seen once on the tested phone. The cause is not found yet. If the
  picture is still there after 10 minutes, hold the power key for 15 seconds. BB10 starts; then switch to Android again.
  Nothing has to be installed again.
  Naples 그림에서 10분 넘게 멈춰 있으면 전원 버튼을 15초 누르세요. BB10이 켜지면 다시 안드로이드로 넘어가면 됩니다. 재설치는 필요 없습니다.
- "System UI isn't responding" can appear now and then. The cause is not found yet.

**Update from an earlier version:** run `Install Naples` of this version. Your Android data stays. Back up what matters first.

## New in 0.2.2

- **Phones with fragmented storage.** BB10 stores the image files in separate ranges (extents), and how many differs from phone
  to phone. 0.2.1 took 256; one reported Q10 had 1,682 and could not be installed. 0.2.2 takes 8,192.
- **An installation that ended well, but Android did not start.** This could happen with about 257 to 398 extents. Fixed.
- **The extents are counted first.** If there are too many, the installer says so before it sends the images.
- **A guide for the parts:** [English](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-manual.md),
  [한국어](https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-manual.ko.md). Where the graphics driver comes
  from, how the extents are joined, and the official pages to follow.

1,682 and 8,192 extents were tried on a computer only, **not yet on a phone**. The tested phone had 78.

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
of `Naples-0.2.3-Q10.zip`, connect and unlock the phone, open `Install Naples` and follow the window. **Rooting may erase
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

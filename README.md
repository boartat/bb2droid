<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright The bb2droid Authors -->

# Naples: Android 12L for the BlackBerry Q10 (bb2droid port)

<p align="center"><img src="docs/images/naples-banner.png" width="720" alt="Naples: a bb2droid fork for BlackBerry Q10"></p>

> **0.2.3이 사실상 최종본입니다. 이 프로젝트는 기술 실증이 목표였기 때문에 추가 업데이트는 하지 않을 예정입니다.**
>
> **작성자는 다른 프로젝트로 넘어갈 예정이지만, 기여는 계속 받습니다. 기여하고 싶으신 분은 언제든지
> [이슈](https://github.com/boartat/bb2droid/issues)로 연락해 주세요.**

bb2droid의 Q10 포팅 버전입니다. 안드로이드 12L, 리니지os 기반입니다.

**제가 아는 한, 순정 Q10에서 돌아가는 안드로이드를 소스와 설치 파일까지 전부 공개한 첫 사례입니다.** (2026년 12월 29일 기준)

**최초 공개:** 소스 2026년 12월 28일, 설치 파일([0.2.0](https://github.com/boartat/bb2droid/releases/tag/v0.2.0-naples)) 2026년 12월 29일 (한국 시간)

**[Naples 0.2.3 내려받기](https://github.com/boartat/bb2droid/releases/tag/v0.2.3-naples)** ·
**[초보자용 설치 설명서](docs/naples-install.ko.md)** · **[루팅 설명서](docs/naples-root.ko.md)** ·
**[개발자용 문서: 드라이버 합치기, 수동 설치](docs/naples-manual.ko.md)** ·
**[Q10에서 알아낸 것](#what-was-found-on-the-q10)**

작성자는 BlackBerry Limited와 어떠한 제휴, 보증, 협력관계도 없는 개인입니다. 이 저장소의 모든 코드, 문서 및 하드웨어 정보는
연구 및 교육 목적으로 무료로 배포되며, 어떠한 형태의 보증 없이 있는 그대로 제공됩니다. 
이 프로젝트의 코드와 문서는 LLM(대규모 언어 모델)의 도움을 받아 작성했습니다. 내용이 길고 어려울 수 있으니, 궁금한 점은 AI에게 문서를 보여 주고 물어보시면 편합니다.
바탕이 된 bb2droid 원본도 LLM으로 만든 프로젝트라, **설치할 때도 LLM의 도움을 받는 것을 권합니다.** AI에게 붙여 넣을 글은
[설치 설명서](docs/naples-install.ko.md#aillm의-도움을-받아-설치하기-권장)에 있습니다.
감사드립니다.

---

> **0.2.3 is, in effect, the final version. The goal of this project was to show that it can be done, so no further updates are
> planned.**
>
> **The author is moving on to other projects, but contributions are still welcome. If you would like to contribute, get in
> touch at any time: [open an issue](https://github.com/boartat/bb2droid/issues).**

Naples runs Android 12L (LineageOS 19.1) on the BlackBerry Q10. It is a fork of
[meowingwhitey/bb2droid](https://github.com/meowingwhitey/bb2droid), which is for the BlackBerry Classic, and not the
original project. Its code and documentation were written with a large language model (LLM),
as the original's were, and **we recommend the help of an LLM for the installation too**: the
[guide](docs/naples-install.md#install-with-the-help-of-an-ai-recommended) has a text to paste.

**As far as I know, this is the first public release, with source code and install files, of Android running on the original
hardware of the Q10** (as of 29 December 2026).

**First published:** source code on 28 December 2026, install files ([0.2.0](https://github.com/boartat/bb2droid/releases/tag/v0.2.0-naples)) on 29 December 2026 (Korean time).

**[Download Naples 0.2.3](https://github.com/boartat/bb2droid/releases/tag/v0.2.3-naples)** ·
**[Beginner's guide](docs/naples-install.md)** · **[For developers: driver, installing by hand](docs/naples-manual.md)** ·
**[What was found on the Q10](#what-was-found-on-the-q10)**

The phone still starts BlackBerry 10. A program under BB10 then stops it and hands the phone to Linux, and Android starts
from files in BB10's own data partition. The bootloader stays locked, no microSD card is needed, and a restart brings BB10
back. How it works: [docs/architecture.md](docs/architecture.md) (the original project's text).

## Pictures

<table>
<tr>
<td><img src="docs/images/naples-switching.jpg" width="150" alt="BlackBerry Q10: Boot Chooser under BB10"></td>
<td><img src="docs/images/naples-boot.jpg" width="150" alt="BlackBerry Q10: Start picture"></td>
<td><img src="docs/images/naples-home.jpg" width="150" alt="BlackBerry Q10: Home screen"></td>
<td><img src="docs/images/naples-quick-settings.jpg" width="150" alt="BlackBerry Q10: Quick settings"></td>
<td><img src="docs/images/naples-camera.jpg" width="150" alt="BlackBerry Q10: Camera"></td>
</tr>
<tr>
<td align="center">Boot Chooser under BB10<br>BB10에서 전환</td>
<td align="center">Start picture<br>시작 화면</td>
<td align="center">Home screen<br>홈 화면</td>
<td align="center">Quick settings<br>빠른 설정</td>
<td align="center">Camera<br>카메라</td>
</tr>
</table>

<p align="center"><img src="docs/images/naples-start.gif" width="250" alt="From BB10 to the Android home screen"><br>BB10 → Android<br>About 1 min 47 s in real time, waiting not included</p>

## New in 0.2.3

The status bar and the home gesture work as soon as the first setup is done. In 0.2.1 and 0.2.2 both could stay locked until a
restart.

첫 설정을 마치면 상단바와 홈 제스처가 바로 됩니다. 0.2.1과 0.2.2에서는 재시작할 때까지 잠겨 있을 수 있었습니다.

## New in 0.2.2

Phones with fragmented storage can be installed: up to 8,192 extents instead of 256. The whole list is in
the [release notes](devices/classic/boot/naples-release-notes.md#new-in-022).

저장 공간이 단편화(fragmentation)된 폰에도 설치할 수 있습니다. 한도가 익스텐트(extent) 256개에서 **8,192개**로 늘었습니다. 1,682개로 제보된 폰도
한도 안이지만, 그런 실제 폰에서는 아직 확인하지 못했습니다.

## New in 0.2.1

Recorded on the phone itself. These screen changes were made in this project for the square display of the Q10.
Q10의 정사각형 화면에 맞춰 이 프로젝트에서 직접 고친 화면들이며, 실제 폰에서 녹화했습니다.

<table>
<tr>
<td><img src="docs/images/naples-021-recent-apps.gif" width="230" alt="Naples 0.2.1: recent apps"></td>
<td><img src="docs/images/naples-021-quick-settings.gif" width="230" alt="Naples 0.2.1: quick settings"></td>
<td><img src="docs/images/naples-021-power-menu.gif" width="230" alt="Naples 0.2.1: power menu"></td>
</tr>
<tr>
<td align="center">Recent apps keep their size<br>최근 앱 넘기기</td>
<td align="center">Quick settings fold cleanly<br>빠른 설정 접기</td>
<td align="center">Power menu that fits<br>화면에 맞춘 전원 메뉴</td>
</tr>
<tr>
<td><img src="docs/images/naples-021-lock-screen.jpg" width="230" alt="Naples 0.2.1: lock screen"></td>
<td><img src="docs/images/naples-021-gesture-settings.jpg" width="230" alt="Naples 0.2.1: gesture settings"></td>
<td><img src="docs/images/naples-021-headset-icon.jpg" width="230" alt="Naples 0.2.1: headset icon in the status bar"></td>
</tr>
<tr>
<td align="center">Lock icon beside the clock<br>시계 옆 자물쇠</td>
<td align="center">Gesture bar size can be set<br>내비게이션 바 크기 조절</td>
<td align="center">Headset icon in the status bar<br>상단바 이어폰 아이콘</td>
</tr>
</table>

The graphics chip also runs faster (400 MHz instead of 192 MHz), and the charger is noticed at once. The whole list is in the
[release notes](devices/classic/boot/naples-release-notes.md#new-in-021).

## Supported devices

| Device | Firmware | State |
|---|---|---|
| BlackBerry Q10, model **SQN100-3** | BB10 10.3.3.3216 | Supported. Tried on one phone |
| Other Q10 models (SQN100-1, -2, -4, -5) | | Not tried. The installer refuses them and changes nothing |
| BlackBerry Classic (Q20) | | Not this branch. Use the [original project](https://github.com/meowingwhitey/bb2droid) or [giannoccarol's fork](https://github.com/giannoccarol/bb2droid) |
| Other BB10 phones (Z10, Z30, Passport, …) | | Not supported |

Do you have another Q10 model and want to help? Open an [issue](https://github.com/boartat/bb2droid/issues) with the model.

## Status

| Part | State | Notes |
|---|---|---|
| Display, GPU, two cores | working | The installer fetches the graphics driver |
| Touch, keyboard, keyboard light, side keys | working | |
| Speaker, earpiece, microphone | working | |
| Wi-Fi, Bluetooth | working | The phone copies the firmware files from its own BB10 |
| Rear and front camera | working | Photo and video. The flash was not checked |
| Sensors, vibration, LED | working | Automatic brightness was not checked |
| Battery level, charging | working | Stops when full. A long charge from a nearly empty battery was not watched |
| Internal storage | working | No microSD card needed |
| Starting Android with the installer or the Boot Chooser app | working | Up to about 8 minutes of waiting, then the start of Android |
| Automatic start after switching the phone on | partly | Seen to begin by itself and start preparing the switch; that start was not recorded to its end. The Boot Chooser app is the way around it |
| Calls, SMS, mobile data | untested | The radio starts. No SIM card was available |
| NFC | working | Reading, tried with one card. Writing a tag and card payment were not tried |
| GPS | works | First position after 9 minutes at a window, with an error of 442 m that went down to 136 m within a minute; not tried outdoors. Turn on Location Services in BB10 before starting Android; otherwise the modem may keep GPS locked |
| Headset jack | working | Stereo sound and the headset's microphone. The button on the cable was not checked |
| VoLTE | missing | |
| Deep sleep | missing | Standby uses more battery |
| SELinux | permissive | It records and does not block |

## What was found on the Q10

The Q10 is close to the BlackBerry Classic, but not the same. These facts were measured on one phone (SQN100-3) or read from the
programs of its own BB10. Pins, addresses, clocks and the patches are in **[docs/q10-port.md](docs/q10-port.md)**.

| Part | What was found |
|---|---|
| Shared with the Classic | The watchdog files of BB10, the sound chip (WCD9310), the Wi-Fi and Bluetooth chip (BCM4334) and the sensors. The Wi-Fi calibration is another one |
| Switch to Linux | The display must still be lit when Linux takes over. BB10's lock screen turns it off after a few seconds, so the Boot Chooser keeps waking it |
| Display | OLED, taken over in video mode. A new picture shows only when the display controller is given the new buffer and the vertical sync is waited for |
| Keyboard | The key scanner often reports nothing in the state BB10 leaves it. Switching it off and on once fixes it |
| Cameras | Both are behind an image processor (M9MO) that the Classic does not have. It delivers finished JPEGs. Its program is in its own flash and is never written |
| Sound | BB10 leaves an interrupt switched on that stopped the sound chip at the first recording. Clearing it fixes that |
| Headset jack | A chip that BB10 calls "Spark", in the variant from Texas Instruments |
| NFC | Inside Secure MicroRead |
| GPS | It is in the modem, which can keep it locked until Location Services is turned on in BB10 |
| Battery | BB10 leaves charging off when the battery is full, so Linux has to start it again |
| Internal storage | BB10's `dd` cannot begin a write at 2 GiB or beyond in a file. The same files lay in 78 and 93 extents on this phone, and in 1,682 on a reported one |

### Q10에서 알아낸 것

Q10은 블랙베리 클래식과 비슷하지만 같지 않습니다. 아래 내용은 폰 한 대(SQN100-3)에서 직접 측정했거나, 그 폰에 있는 BB10 프로그램에서 확인한
것입니다. 핀 번호, 주소, 클럭, 커널 패치는 **[docs/q10-port.md](docs/q10-port.md)**(영어)에 있습니다.

| 부분 | 알아낸 것 |
|---|---|
| 클래식과 같은 것 | BB10의 워치독(watchdog) 파일, 사운드 칩(WCD9310), Wi-Fi·블루투스 칩(BCM4334), 센서. Wi-Fi 보정 파일은 다릅니다 |
| 리눅스로 전환 | 리눅스가 넘겨받을 때 화면이 켜져 있어야 합니다. BB10 잠금 화면은 몇 초 뒤 꺼지므로 Boot Chooser가 계속 깨웁니다 |
| 화면 | OLED이고 비디오 모드(video mode)로 넘겨받습니다. 디스플레이 컨트롤러에 새 버퍼를 알려 주고 수직 동기(vsync)를 기다려야 그림이 바뀝니다 |
| 키보드 | BB10이 남긴 상태에서는 키 입력이 안 잡힐 때가 많습니다. 키 스캐너를 한 번 껐다 켜면 됩니다 |
| 카메라 | 앞뒤 카메라 모두 클래식에는 없는 이미지 프로세서(M9MO)를 거칩니다. 완성된 JPEG를 내보냅니다. 칩 안의 프로그램은 절대 덮어쓰지 않습니다 |
| 소리 | BB10이 켜 둔 인터럽트(interrupt) 때문에 첫 녹음에서 사운드 칩이 멈췄습니다. 이것을 지우면 해결됩니다 |
| 이어폰 단자 | BB10이 "Spark"라고 부르는 칩이고, 텍사스 인스트루먼트(TI) 제품입니다 |
| NFC | Inside Secure의 MicroRead 칩입니다 |
| GPS | 모뎀 안에 있습니다. BB10에서 위치 서비스를 켜기 전에는 모뎀이 잠가 둘 수 있습니다 |
| 배터리 | BB10은 완충되면 충전을 꺼 둡니다. 그래서 리눅스가 나중에 다시 켜야 합니다 |
| 내장 저장소 | BB10의 `dd`는 파일의 2GiB 이후 위치에서 쓰기를 시작하지 못합니다. 같은 파일들의 익스텐트(extent)가 이 폰에서는 78개와 93개, 제보된 다른 폰에서는 1,682개였습니다 |

The way from BB10 to Linux was found by [bb2droid](https://github.com/meowingwhitey/bb2droid), and Android on the internal storage
by [giannoccarol](https://github.com/giannoccarol/bb2droid).
BB10에서 리눅스로 넘어가는 방법은 원본 bb2droid가, 내장 저장소에 설치하는 방법은 giannoccarol이 알아낸 것입니다.

## Risks

- **Do not rely on this phone for emergency calls.** They were never tested.
- **You can lose the phone.** The method runs privileged code on hardware it was not made for, and was tried on one phone.
- **Rooting erases the phone.** Installing Naples afterwards keeps BB10 and its files. Back up first.
- **Security is weak.** The phone stays rooted, SELinux does not block, and this is a `userdebug` build. Do not use it for
  banking or work.
- **Do not leave it charging unattended** while it runs Android.

The full [disclaimer](docs/naples-install.md#disclaimer) is in the guide ([한국어](docs/naples-install.ko.md#면책사항)).

## Building from source

[docs/building.md](docs/building.md) describes the build. For the Q10 the kernel configuration is
`kernel/msm8960/q10-naples-release.config`, and the Android build for the internal storage is made with
`Q20_STORAGE=emmc`. Other documents in `docs/` are the original project's and are about the Classic, unless their name says
`naples` or `q10`. Its README is kept in [docs/classic-readme.md](docs/classic-readme.md).

## Repository layout

| Path | Contents |
|---|---|
| `bb10/` | What runs under BB10: the loader, the payload, the boot chooser and its app, the autostart hook, helper tools |
| `kernel/msm8960/` | The Linux 3.4 kernel as a pinned base commit plus a patch series, with its build and checks |
| `android/` | The LineageOS 19.1 build environment, manifests, carried patches, ramdisk tool, and a host test of the flavours (`android/hosttest/`) |
| `devices/classic/` | Everything specific to the phone. The name is the original project's; on this branch it is changed for the Q10: Android device tree, BB10-side profile, boot configurations, hardware tables, and `android/flavours.json`, the definition of the `standard` and `dev` flavours that the Android build and the release assembly read |
| `devices/_template/` | Skeleton for another device |
| `installer/` | The installer and uninstaller (`installer/bb2droid`), run on a computer; `installer/sdcard/` holds the card layout and write plan |
| `tools/release/` | Release assembly: checks finished build outputs and makes the folder the installer installs from |
| `tools/perf/` | Performance measurements on a phone (boot, app launch, scrolling, memory, CPU, battery) and the computer-side summaries. Developer tool, not supported |
| `tools/` (other folders) | Developer tools. Not needed to run Android, not supported |
| `artwork/` | The boot picture and its generators |
| `docs/` | Documentation |
| `LICENSES/` | Licence texts |

Build inputs that cannot be redistributed live in a git-ignored `local/` folder that you fill
yourself; [docs/building.md](docs/building.md) lists them.

## Licence

- The project's own code, scripts and documentation, and the Android device tree: Apache-2.0.
- The kernel patch series in `kernel/msm8960/patches/`: GPL-2.0-only.
- A patch against another project (`android/patches/`) is under that project's licence.
- Files adapted from other work keep their original notices.

Every source file carries an SPDX identifier or the notice of the work it was adapted from. See
[LICENSE](LICENSE), [LICENSES/](LICENSES/), [NOTICE](NOTICE) and
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md). The repository contains no BlackBerry firmware,
no GPU driver, no Wi-Fi or Bluetooth firmware and no Google apps.

## Building your own on Naples

You may change Naples and publish your own ROM. Please keep the credit of everyone whose work is in it:

| What you use | Credit |
|---|---|
| **The Q10 port:** kernel patches 0158 to 0172, display, touch and keyboard, cameras, headset jack, NFC, GPS, battery, the changes for the square display, fragmented storage, the Naples installer | **Naples by [boartat](https://github.com/boartat/bb2droid)** |
| The handoff from BB10 to Linux, the kernel work and the base of everything | [bb2droid by meowingwhitey](https://github.com/meowingwhitey/bb2droid) |
| Android on the internal storage | [giannoccarol](https://github.com/giannoccarol/bb2droid) |

One line is enough, for example: *Based on Naples by boartat, a Q10 port of bb2droid by meowingwhitey.* The licences ask for a
little more: keep the copyright notices and [NOTICE](NOTICE) (Apache-2.0), and publish the source of your kernel when you publish
its image (GPL-2.0). How to build: [docs/building.md](docs/building.md) and [docs/q10-port.md](docs/q10-port.md).

**Naples를 고쳐서 자신만의 롬을 만들고 배포해도 됩니다.** Q10 포팅 부분(위 표의 첫 줄)을 쓰면 **boartat의 Naples**를, 바탕이 된 부분은
원본 bb2droid(meowingwhitey)와 내장 저장소 설치(giannoccarol)를 함께 적어 주세요. 저작권 표시와 [NOTICE](NOTICE) 파일은 지우지 않고, 커널
이미지를 배포할 때는 커널 소스도 공개해야 합니다.

## Unofficial project

Naples is an independent, unofficial project. It is not affiliated with, endorsed by or supported by BlackBerry Limited,
the LineageOS project, Google LLC, Qualcomm or the original bb2droid project. It comes with no warranty; you use it at your
own risk.

BlackBerry, BlackBerry Q10, BlackBerry Classic and QNX are trademarks of BlackBerry Limited. Android is a trademark of
Google LLC. LineageOS is a trademark of LineageOS LLC. Qualcomm and Adreno are trademarks of Qualcomm Incorporated. Linux is
a trademark of Linus Torvalds. All other names belong to their owners and are used here only to identify the hardware and
software involved.

## Questions and problems

For Naples: [issues of this repository](https://github.com/boartat/bb2droid/issues), in Korean or English. Remove serial
numbers, the IMEI, the PIN and network names first. Please do not take Naples questions to the original project.

## Credits & Acknowledgements

bb2droid stands on the work of many others. Thank you to:

**For Naples, the Q10 port of this fork**

- **[boartat](https://github.com/boartat/bb2droid)** – Naples: the port to the Q10.
- **[meowingwhitey](https://github.com/meowingwhitey/bb2droid)** – the original bb2droid: the handoff from BB10 to Linux,
  the kernel work and everything below.
- **[giannoccarol](https://github.com/giannoccarol/bb2droid)** – the installation on the internal storage, without a
  microSD card.
- **He11kern** – contributions to AutoRoot V4, named in its release notes.
- **[simoneluconi, GalaxyCameraRevived](https://github.com/simoneluconi/GalaxyCameraRevived)** – a kernel driver for the
  M9MO camera processor, used as a reference.

**For bb2droid, as the original project lists them:**

**Foundations**

- **The Android Open Source Project** – the operating system, and the gralloc module the
  Classic's graphics buffer modules are adapted from.
- **LineageOS** – LineageOS 19.1, and the kernel base tree
  [`LineageOS/android_kernel_sony_msm8x60`](https://github.com/LineageOS/android_kernel_sony_msm8x60).
- **LineageOS-UL** – the forks that keep Android 12L running on a 3.4 kernel without eBPF, and
  the base manifest this build syncs from.
- **The Linux kernel community, Qualcomm / Code Aurora Forum and Sony** – Linux 3.4 and the
  MSM8960 platform, PMIC, display, kgsl and bcmdhd drivers the Classic board support builds on.
- **followmsi** – the MSM8960 display, audio and media HALs for LineageOS 19.1 used by this build,
  and the Nexus 7 (flo) trees that served as the reference for a 3.4-kernel device on 12L.

**Authors of carried Android patches**

- **Roman Stratiienko** – the two `frameworks/base` changes that turn off the stretch overscroll
  and the patterned ripple, effects an Adreno 225 cannot afford.
- **Masahiro Yamada** – the kbuild change that creates the kernel output directory, without
  which the Android build cannot build a 3.4 kernel.
- **Duy Truong** – bracket checking in `SQLiteTokenizer`, needed by current LineageOS providers.
- **Danny Lin** – the app signature spoofing change (forward-ported from work by gudenau). It is
  carried here only so that the build can take it out again.

**BlackBerry 10 groundwork**

- **AutoRoot ([bb10.root.sx](https://bb10.root.sx))** – root access on BB10, which everything
  here starts from, and its add-on start mechanism that the boot chooser uses.
- **[`bb10mt`](https://github.com/bb10root/bb10mt)** – the flashing tool used to root the phone.
- **Preservers of the BlackBerry 10 Native SDK** – the SDK is no longer offered by its maker; the
  BB10-side programs are built against its headers and libraries.

**Binaries and assets** (none are in this repository)

- **Qualcomm** – the Adreno 225 user-space driver and microcode.
- **AdrianDC** – the public Sony vendor repository from which the driver is fetched at pinned
  commits.
- **linux-firmware** – the two Adreno 225 microcode files built into the kernel, with redistribution terms.
- **MindTheGapps** – the optional Google apps package.
- **The DejaVu fonts project, Bitstream and Tavmjong Bah** – the typeface the boot chooser app's
  bitmap font is rendered from.
- **Google** – the Android robot in the boot picture and the app icon. The Android robot is
  reproduced or modified from work created and shared by Google and used according to terms
  described in the Creative Commons 3.0 Attribution License.

**Tools**

- **iw (Johannes Berg and contributors), libnl, wpa_supplicant (Jouni Malinen and
  contributors)** – the Wi-Fi diagnostics ramdisk.
- **BusyBox** – the shell of the test kernel's built-in ramdisk.
- **The Android NDK (LLVM/clang), GNU binutils and GCC 4.9** – the toolchains: clang compiles the
  BB10-side programs, binutils links them, GCC builds the kernel.
- **Unicorn** – the CPU emulator that runs the loader's and the payload's machine code in the
  host tests. **Pillow** – font and picture generation.

**Knowledge**

- **stanw47, *Blackberry-Classic-Research*** – public notes on the Classic's hardware and BB10
  internals.
- **BBAndroids, balika011 and Guizmox** – LineageOS on the BlackBerry Passport: proof that BB10
  hardware can run Android natively.
- **xerpi (vita-baremetal-loader), fail0verflow (ps4-kexec), linux-3ds, linux-wiiu, the
  kexec-hardboot authors, Open Surface RT and mainline4lumia** – prior art in leaving a vendor
  operating system for Linux. No code was taken.
- **aimindseye (SableOS for the Zinwa Q25)** – the idea of scroll keys in the key character map,
  re-implemented here.
- **Solder Party** – the BBQ20KBD schematics, a reference for the keyboard module.
- **Maintainers of 3.4-kernel device trees on Android 12L** (Samsung klte and jf, HTC and Sony
  MSM8960 devices, Exynos 4412 devices) and **phhusson** – configuration choices for old kernels.
- **postmarketOS and the mainline MSM8960 and freedreno developers** – the state of mainline
  support for this SoC and GPU.
- **CrackBerry and XDA forum members** – threads on BB10 firmware and failure modes that shaped
  this project's safety rules.

Licences and required notices of third-party components are in
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

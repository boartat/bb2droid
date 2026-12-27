<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright The bb2droid Authors -->
# Naples 0.1: Android 12L for the BlackBerry Q10

An unofficial LineageOS 19.1 build for the BlackBerry Q10 (SQN100-3, BB10 10.3.3.3216), ported from
[bb2droid](https://github.com/meowingwhitey/bb2droid). Early test version, tried on one phone.
Neither LineageOS nor BlackBerry made or approved it.

**Do not rely on it for emergency calls.** Calls, SMS and mobile data have never been tried with a SIM card.

## Before you install

- Everything on the microSD card is erased. BB10 on the internal storage stays.
- The phone must be rooted with AutoRoot.
- Other models and other BB10 versions are not supported.

## Works

Display, GPU, touch, keyboard, speaker, microphone, Wi-Fi, Bluetooth, both cameras, sensors, vibration, LED,
battery level, charging, screen recording.

## Starts, not proven

NFC, GPS, headset, modem.

## Missing

- VoLTE.
- SELinux runs in permissive mode, and the images are signed with the public Android test keys. Anyone can make an
  app that this system trusts as its own. Do not keep anything important on it.
- Temperature calibration: every phone has its own values. Without them the kernel uses estimates.

## Not included, on purpose

- The Adreno GPU driver: you download it yourself and add it with `tools/release/gpu-driver/fill.py`.
- BlackBerry's Wi-Fi and Bluetooth files: the installer copies them from your own phone.

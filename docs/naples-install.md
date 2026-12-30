<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright The bb2droid Authors -->

# Installing Naples

[한국어](naples-install.ko.md) · [The driver and the joining of the images, part by part](naples-manual.md)

Naples adds Android 12L (LineageOS 19.1) to a BlackBerry Q10. BB10 is not erased and stays beside it.

> **Before you decide**
> - This is an early version, tried on one phone. Neither LineageOS nor BlackBerry made or approved it.
> - **Do not rely on it for emergency calls.** Calls, SMS and mobile data were never tried with a SIM card.
> - Its security is weak (SELinux only logs, it does not block). Keep no banking apps or important data on it.
> - You install it at your own risk. Read the [disclaimer](#disclaimer) first.

## What you need

| You need | How to check |
|---|---|
| A BlackBerry Q10, model **SQN100-3** | Settings > About on the phone |
| BB10 version **10.3.3.3216** | Settings > About on the phone |
| **About 9 GB** free on the phone, battery at 30% or more | The installer tells you when it is not enough |
| A USB cable that carries data | A charge-only cable does not work |
| A Mac or a Windows 10/11 computer that is online, with about 10 GB free | Windows has not been tried yet |

You do not need a microSD card.

## Step 1. Root the phone (once)

Is it rooted with AutoRoot already? Go to step 2.

This is the hardest step, and it **may erase everything on the phone. Back up your photos and contacts first.** The
rooting tool is somebody else's work and cannot be part of this download, so follow its own page:

1. Root the phone as the [AutoRoot V4 page](https://bb10.root.sx/blog/autoroot-v4) describes.
2. Download the key file `id_rsa4x` from the same page into your **Downloads** folder. If you put your own key on the
   phone when you rooted it, use that one.

Anyone can download `id_rsa4x`. Do not connect the phone to computers you do not know.

## Step 2. Download Naples

1. Get the zip that starts with `Naples` from the [releases page](https://github.com/boartat/bb2droid/releases).
2. Unzip **all** of it. On Windows: right-click, Extract All.

## Step 3. Install

1. Connect the phone with USB and unlock BB10.
2. Open the installer in the unzipped folder:
   - **Windows:** double-click `Install Naples.bat`. If "Windows protected your PC" appears, choose More info, then Run
     anyway.
   - **Mac:** right-click `Install Naples.command` and choose Open. If it is blocked, choose Open Anyway in System
     Settings > Privacy & Security.
3. Press Enter when the window asks. The rest goes by itself, in about one hour the first time.

Leave the cable in and the phone unlocked. If it is interrupted, open the same file again: it goes on where it stopped.

## Step 4. Use it

- When you switch the phone on, BB10 starts first. Unlock it and leave it: after 10 seconds it goes on to Android, which
  takes 5 to 10 minutes.
- If it does not, open BlackBerry World once, or tap Start Android in the **Boot Chooser** app in BB10.
- To use BB10, choose "Stay on BB10" during the countdown.
- To go back from Android to BB10, restart the phone.

## When something goes wrong

| What you see | What to do |
|---|---|
| "The phone is not connected yet" | Try another cable or USB port. On a Mac, allow the accessory to connect |
| "The phone is connected but does not answer yet" | Unlock it and open BlackBerry World once |
| Python is missing | Install it as the window says, then open the installer again |
| The screen is black or stuck | Hold the power key for 15 seconds, or take the battery out and put it back. BB10 starts |

If that does not help, read the log file named at the end of the window and open an
[issue](https://github.com/boartat/bb2droid/issues). Remove personal data from it first.

## Updating and removing

- **Update:** download the new zip and repeat step 3. Your apps and files in Android are kept.
- **Remove:** in a terminal, in the unzipped folder, run `python3 installer/bb2droid uninstall`. Android and its files are
  erased, BB10 stays, and the phone stays rooted.

## Disclaimer

- **No warranty:** Naples is free and provided "as is". Nobody promises that it works, is safe or fits a purpose.
- **Limit of liability:** as far as the law allows, the authors and contributors are not liable for a broken phone, lost
  data, network charges or any other damage from installing or using it. You decide to install it, at your own risk.
- **Emergency calls:** they were never tested. If you may need one, carry another phone.
- **Data:** back up what matters first. Rooting may erase the phone.
- **Security:** a rooted phone with this system is less secure than the original. It is not advised for banking,
  authentication or work.
- **Warranty and rules:** rooting and installing may end the support of the maker or the carrier. Following the law where
  you live and your carrier's terms is up to you.
- **Tools and files of others:** AutoRoot and the graphics driver are not made by this project and have their own terms.
- **Unofficial:** not connected with or approved by LineageOS, BlackBerry, Google or Qualcomm. Trademarks belong to their
  owners.

The exact terms of the source code are in each file's licence ([Apache-2.0](../LICENSE), GPL-2.0 and others, see
[NOTICE](../NOTICE)). Where this text and a licence differ, the licence counts.

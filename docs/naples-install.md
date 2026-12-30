<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- Copyright The bb2droid Authors -->

# Installing Naples (for beginners)

[한국어](naples-install.ko.md) · [For developers: the driver and installing by hand](naples-manual.md)

Naples adds Android 12L (LineageOS 19.1) to a BlackBerry Q10. BB10 is not erased and stays beside it.

> **Before you decide**
> - This is an early version, tried on one phone. Neither LineageOS nor BlackBerry made or approved it.
> - **Do not rely on it for emergency calls.** Calls, SMS and mobile data were never tried with a SIM card.
> - Its security is weak (SELinux only logs, it does not block). Keep no banking apps or important data on it.
> - You install it at your own risk. Read the [disclaimer](#disclaimer) first.

## Install with the help of an AI (recommended)

The code and documentation of the [original bb2droid](https://github.com/meowingwhitey/bb2droid), which Naples is based on,
were written with a large language model (LLM), and it advises you to have an AI read the documentation to you. The same goes
for Naples: **we recommend an AI assistant such as ChatGPT, Claude or Gemini beside you while you install.** To do it alone, go
on to [What you need](#what-you-need).

- **A chat assistant:** paste the text below and go step by step. Show it the words or a photo of the window.
- **An assistant that runs commands on your computer** (Claude Code, Codex and others): open it in the unzipped folder and
  paste the same text.

```
I want to install Naples on a BlackBerry Q10 (SQN100-3). I am a beginner.
Read these pages first, then take me through them one step at a time, in plain words. Go on when I say "done".
https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-install.md
https://github.com/boartat/bb2droid/blob/naples-q10/docs/naples-manual.md
Rules: do not make up commands that are not in the pages. Before anything that erases data on the phone, tell me and wait for my OK.
My computer is (Windows 11 / a Mac), and I am at (step 1 / step 2 / step 3).
```

An AI can be wrong. Where it differs from this page, follow this page. Never show it passwords, the contents of an SSH private
key you made yourself, the IMEI or the PIN.

## What you need

| You need | How to check |
|---|---|
| A BlackBerry Q10, model **SQN100-3** | Settings > About on the phone |
| BB10 version **10.3.3.3216** | Settings > About on the phone |
| **About 9 GB** free on the phone, battery at 30% or more | The installer tells you when it is not enough |
| A USB cable that carries data | If the phone only charges and the computer does not react, use another cable |
| A Mac or a Windows 10/11 computer that is online, with about 10 GB free | A Mac was tried. For Windows, see below |

You do not need a microSD card.

**Windows:** the installer is written for Windows too, but we have not tried it there. One person reported what
looked like a permission error on opening it, and that the key file (SSH key) could not be dragged in when it was opened as
administrator. The cause is not known yet. If you can use a Mac, do step 3 on the Mac. On Windows, do not open it as
administrator, and keep `id_rsa4x` in Downloads, where it is found by itself.

**Time:** rooting needs a download of about 3 GB and resets the phone, so do not hurry it. Naples takes about one hour the
first time.

### Words on this page

| Word | Meaning |
|---|---|
| Root, rooting | Opening the phone so that its system can be changed |
| Key file (SSH key) | The file the computer uses to get into the phone; here `id_rsa4x` |
| Autoloader | A file that installs BB10 on the phone again |
| Image | A large file that holds a whole part of Android |
| Handoff | The moment BB10 stops and Android starts |
| Development Mode | The BB10 setting that lets a computer connect (also called Developer Mode) |
| SSH | The way the computer gets into the phone over USB |
| Boot Chooser | The app in BB10 that starts Android |

## Step 1. Root the phone (once)

Is it rooted with AutoRoot already? Check that you have the key file, then go to step 2.

This is the hardest step, and it **may erase everything on the phone. Back up your photos and contacts first.** The
rooting tool is somebody else's work and cannot be part of this download, so follow its own page:

1. Root the phone as the [AutoRoot V4 page](https://bb10.root.sx/blog/autoroot-v4) describes.
2. Download the key file (SSH key) `id_rsa4x` from the same page into your **Downloads** folder. The installer finds it there.
   Do not open or rename it. If you put your own SSH key on the phone when you rooted it, use that one:
   leave `id_rsa4x` out of Downloads, and the window asks for the key file. It cannot use a key with a passphrase.

Anyone can download `id_rsa4x`. Do not connect the phone to computers you do not know.

**Check:** BB10 told you that the rooting is complete after you opened BlackBerry World, and `id_rsa4x` is in Downloads.

## Step 2. Download Naples

1. Open the [releases page](https://github.com/boartat/bb2droid/releases).
2. Under **Assets** of the newest version, choose `Naples-…-Q10.zip`, about 640 MB. This one file is enough. You do not need
   `…-images.zip` (the images alone), the `.sha256` files or "Source code".
3. Unzip **all** of it.
   - **Windows:** right-click the zip and choose Extract All. Do not start the installer from inside the zip.
   - **Mac:** double-click the zip.

**Check:** the new `Naples-…` folder holds `Install Naples.bat`, `Install Naples.command`, `installer` and `release`.

## Step 3. Install

### Before you begin

1. Charge the phone to 30% or more.
2. Set BB10's screen to its **brightest**. Android can never be brighter than BB10 was at the handoff.
3. Plug a laptop in and keep it from going to sleep.

### Connect the phone (important)

If the phone does not connect, look here first. Follow the order.

1. **Turn on Development Mode.** In BB10: Settings > Security and Privacy > Development Mode. If it asks for a password, enter
   the phone's. On the tested phone the computer recognised the phone only with this on. **BB10 turns Development Mode off at
   every restart**, so turn it on again after one.
2. **Unlock the phone and keep its screen on.** A locked phone does not answer, or stops the installation. Look at it now and
   then until the installation ends.
3. **Connect the USB cable.** If the computer asks whether to allow the accessory, choose Allow.
4. **Open BlackBerry World once.** After a restart of the phone, opening it starts the root access, which can take about three minutes. It does not matter if the
   app only keeps loading.
5. **Wait for SSH.** SSH is the way the computer gets into the phone. The phone's address `169.254.0.1` comes up first, SSH a
   little later. If the address is there and nothing answers yet, nothing is broken: wait a minute or two. The installer keeps
   trying, says "The phone answers." and goes on by itself.

6. **Port 22 of the phone must be open.** It is the door SSH uses. On the phone it opens by itself once 2 and 4 are done. If a
   firewall, a VPN or a security program on the computer blocks connections to port 22 of `169.254.0.1`, the installation cannot
   work: allow them, or turn it off for the time being. Nothing has to be changed in your router.

To look for yourself, run these in a terminal (PowerShell on Windows):

| What | Mac | Windows | When it works |
|---|---|---|---|
| USB | `ping -c 3 169.254.0.1` | `ping 169.254.0.1` | It answers; only SSH is still to come |
| Port 22 | `nc -vz 169.254.0.1 22` | `Test-NetConnection 169.254.0.1 -Port 22` | `succeeded` on a Mac, `TcpTestSucceeded : True` on Windows |

### Open the installer

**Windows**

1. Double-click `Install Naples.bat`. A black window opens.
2. If "Windows protected your PC" appears, choose More info, then Run anyway.
3. If it says "Python is needed", install Python from the page that opens. Tick "Add python.exe to PATH" if you see it. Then
   open `Install Naples.bat` again.
4. If it says that ssh is missing, add "OpenSSH Client" under Optional features in Settings and open it again.

**Mac**

1. Right-click `Install Naples.command` and choose Open.
2. If it is blocked, open System Settings > Privacy & Security and choose Open Anyway near the bottom.
3. If Python is missing and a window offers the developer tools, choose Install. Then open the file again.

### What the window shows

**All you do is press Enter twice:** once at the beginning and once at number 4.

| The window says | What happens | You |
|---|---|---|
| Before you begin | It lists what you need | Check it, press **Enter** |
| `[1/7]` Checking the downloaded files | It checks the files and downloads the graphics driver | Wait |
| `[2/7]` The key (SSH key) of your rooted phone | It looks for `id_rsa4x` | If it is not found, drag it into the window and press Enter |
| `[3/7]` Connecting to the phone | It gets into the phone over USB (SSH). This can take a minute or two | Development Mode on, phone unlocked, screen on |
| `[4/7]` Checking the phone | Model, version and free space. Nothing is changed yet | Read it, press **Enter** |
| `[5/7]` Installing | It sends the Android images. This takes longest | Leave it alone |
| `[6/7]` Test run | It tests whether the phone is ready for the handoff, up to 10 minutes | Leave it alone |
| `[7/7]` Starting Android | The handoff, 5 to 15 minutes | Do not touch the phone or take out the battery |

Leave the cable in and the phone unlocked. If it is interrupted, open the same file again: it goes on where it stopped.

**If number 4 says "ATTENTION: the apps and files in Android are erased"**, think first about what you want to keep. To stop,
type `n` and press Enter.

### The first start of Android

1. The Naples picture appears, and within a few minutes the first setup. Choose the language and Wi-Fi and go to the end.
2. On the home screen, swipe down from the top. If the shade comes down, you are done.
3. **If the Naples picture stays for more than 10 minutes**, hold the power key for 15 seconds. BB10 starts; go on to Android
   again as in [step 4](#step-4-use-it). Nothing has to be installed again. This happened once on the tested phone, and the
   cause is not found yet.

### When the phone says "Start Android" or "Switching to Android"

Once Naples has been installed, the Boot Chooser app in BB10 shows these. They do not come from Development Mode, and nothing
is wrong.

| The phone says | Meaning | Tap |
|---|---|---|
| "Starting Android (LineageOS) in 10 s…" | It goes on to Android in 10 seconds | For Android, nothing. **To install or update from the computer, "Stay on BB10"** |
| "Start Android?" | It does not go on by itself and asks you | "Start Android" or "Stay on BB10" |
| "Start Android now?" | It asks once more after you tapped "Start Android" in the app | "Start Android", or "Cancel" |
| "Preparing Android… about 3 min left" | It gets ready for the handoff | Wait. "Hide" only hides the window; "Cancel" stops it and BB10 stays |
| "Switching to Android" | The page that lists the steps of the handoff | Nothing |
| "Switching to Android in about 30 s. Save your work now." | BB10 is about to stop | Save what you were doing in BB10 |
| "Rehearsal" | A test without a handoff; number 6 of the installation | Nothing |

At the handoff BB10 stops, so **the computer's SSH connection to the phone ends too.** At number 7 of the installation that is
normal.

## Step 4. Use it

- When you switch the phone on, BB10 starts first. Unlock it and leave it: after 10 seconds it goes on to Android, which
  takes 5 to 10 minutes.
- If it does not, open BlackBerry World once, or tap Start Android in the **Boot Chooser** app in BB10.
- To use BB10, choose "Stay on BB10" during the countdown.
- To go back from Android to BB10, restart the phone.

## When something goes wrong

| What you see | What to do |
|---|---|
| "The phone is not connected yet" | Check that Development Mode is on. Try another cable or USB port. On a Mac, allow the accessory to connect |
| "The phone is connected but does not answer yet" | Unlock it, keep the screen on, open BlackBerry World once and wait a minute or two for SSH (port 22). See [Connect the phone](#connect-the-phone-important) |
| "Drag the key file …" | Drag `id_rsa4x` into the window and press Enter. A file that ends in `.pub` is the public key and does not work |
| "This phone is not rooted with AutoRoot yet" | Open BlackBerry World and look for the message that the rooting is complete. If none comes, repeat step 1 |
| "There is not enough free space on the phone" | Delete photos, videos or apps in BB10 until 9 GB are free |
| "BB10 stores the image files in too many pieces" | The storage is fragmented. Up to 0.2.1 the limit was 256 extents (the separate ranges a file lies in). Since 0.2.2 it is **8,192**, so install the newest version. There is no need to run the autoloader again. [Numbers of the tested phone](naples-manual.md#joining-the-images) |
| "The graphics driver could not be downloaded" | Check the internet connection, or [download it yourself](naples-manual.md#graphics-driver) |
| "A downloaded file is damaged or missing" | Unzip again. If that does not help, download the zip again |
| Python is missing | Install it as the window says, then open the installer again |
| The screen is black or stuck | Hold the power key for 15 seconds, or take the battery out and put it back. BB10 starts |
| Android is dark | Go back to BB10, set it to its brightest and start Android again. Pull Android's own slider to the end too |
| The shade or the home gesture does not work | A fault of 0.2.1 and 0.2.2. Restart the phone, or update to 0.2.3 |

If the installer does not work at all, the [page for developers](naples-manual.md#when-the-installer-does-not-work) says how to
install from the images by hand. It takes a command line, so we recommend the help of an AI.

If that does not help, show the file named after "Details" at the end of the window to an AI, or open a
[GitHub issue](https://github.com/boartat/bb2droid/issues). Remove personal data from it first: serial numbers, the IMEI, the
PIN and Wi-Fi names.

## Updating and removing

- **Update:** download the new zip and repeat step 3. Your apps and files in Android are kept. Back up what matters anyway.
- **Remove:** in a terminal, in the unzipped folder, run the command below. **Android and its files are erased**, BB10 stays,
  and the phone stays rooted.
  - Mac: `python3 installer/bb2droid uninstall`
  - Windows: `py -3 installer\bb2droid uninstall`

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

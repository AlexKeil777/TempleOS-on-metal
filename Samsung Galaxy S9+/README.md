# TempleOS on the Samsung Galaxy S9+

TempleOS as the phone's whole operating system. Samsung's bootloader starts it on the bare ARM processor, with no Android, no Linux and no emulator underneath, and HolyC is still the language: the command line compiles what you type into ARM machine code and runs it. On the phone TempleOS keeps its own screen, 640x480 in 16 colors with every pixel a 3x3 block. An on-screen keyboard sits on both sides of it, touch drives the mouse, and the power key locks the screen.

> [!WARNING]
> **This has never run on a real phone.** Everything here is built and tested in QEMU, set up like the S9+. The parts that only the phone has (taking over its screen, its buttons, its touchscreen, restarting it) are written from Samsung's kernel sources and have not been tried. Unlocking the bootloader wipes the phone and permanently trips Knox.

![TempleOS on the S9+, held sideways](screenshot.png)

## Using it

Hold the phone sideways with its top to the left, so the power key is on top. TempleOS fills the middle: 1920x1440 of the 2960x1440 panel, unscaled apart from the 3x. Each side holds half of a keyboard in TempleOS's colors and font.

| Do this | and you get |
| --- | --- |
| Tap the TempleOS screen | a left click there; drag to drag |
| **R-Clk**, then tap | a right click (in a `Dir` listing that runs the file) |
| **Pad**, or the Bixby button | touchpad mode: your finger moves the pointer, a tap clicks, tap-then-drag drags. Better for small targets. Again to switch back |
| **Shift**, **Ctrl**, **Alt**, **Fn** | one tap: applies to the next key. Two quick taps: stays on. One more tap: off |
| **Fn** + a digit, `-`, `=` | F1 to F12 |
| **Fn** + arrows, **Fn** + **Bksp** | Home, PgDn, PgUp, End; Ins |
| Volume up / down | scroll, like a mouse wheel |
| Power, short press | screen off and locked; press again for the lock screen, swipe up on either keyboard side to unlock |
| Power, hold 1.5 s | Power off, Restart, Download (mode, for Odin), Cancel |
| Volume down + Power for 7 s | the phone's own forced restart, which always works |

The screen also locks after two minutes without a touch. Ctrl+Alt+C breaks a program that hangs, even `while(TRUE);`, as it does on a PC. Typing is TempleOS's: `Dir;`, `"Hello";`, `Ed("::/Doc/HelpIndex.DD");`, and F1 for help.

## What works and what doesn't

In QEMU it boots to TempleOS's desktop with Terry's start screen and status line in about 9 seconds. HolyC, the editor, the documents, the window manager and the demos and games that don't use x86 assembly all run. Tests in `build.py` type HolyC on the on-screen keyboard, break a `while(TRUE);` with Ctrl+Alt+C, and lock and unlock with the power key.

Not done:

- **No sound from the speakers.** TempleOS's `Snd()` reaches the phone layer, but the S9+'s speakers sit behind Samsung's ABOX audio processor, which needs its own firmware, and then a codec and two amplifiers. There is no driver for any of that yet, so TempleOS is silent.
- **Nothing is saved.** The files live in RAM, as on the USB images. The phone's flash (UFS) has no driver, so everything is gone at power-off.
- **The clock is wrong.** The real-time clock is in the power-management chip, which has no driver; the time starts at the moment the image was built.
- **One CPU core of eight.** No Wi-Fi, cameras, battery level or charging control. TempleOS never had networking.
- **Nothing x86.** Inline x86 assembly, port I/O, the PC speaker and the hard disk installers can't work on an ARM phone.

## Not quite Terry's compiler

Terry's HolyC compiler only produces x86-64 code, and his kernel is x86 assembly talking to PC hardware. Neither can run on an ARM phone. This port uses [Aiwnios](https://github.com/aiwnios/Aiwnios) by nrootconauto, a HolyC compiler and runtime for ARM that carries an adaptation of TempleOS V5.03's HolyC sources. Underneath it runs a small kernel written for this port.

What you see is TempleOS's: its window manager, documents, font, palette and the square-wave `Snd()`. Where Aiwnios's copy looks different from TempleOS V5.03, `build.py` puts Terry's version back. Each change is listed in `SOURCE_CHANGES` with its reason, checked against the ISO in this repo:

| Aiwnios shows | Changed back to TempleOS's |
| --- | --- |
| one maximized terminal | two terminals side by side, each listing its directory |
| "Aiwnios Help Guide" on the start screen, no version title | `Doc/Start.DD` from the ISO, with "TempleOS V5.03" |
| `Vol:` in the status line | `Mem:` and the CPU load, as in TempleOS |
| key plug-ins with lost CP437 characters | `HomeKeyPlugIns.HC` from the ISO |

Differences that remain: the boot drive is `T:` with Aiwnios's file layout (`Src/` holds what TempleOS keeps in `Kernel/`, `Compiler/` and `Adam/`), and with one core there are none of the Seth tasks TempleOS runs on the others.

## Installing

Only for the **SM-G965F** and **SM-G965F/DS** (Exynos 9810). The US, Canadian and Chinese S9+ (SM-G965U, U1, W, 0) have a Snapdragon processor and different hardware; this won't start on them.

1. Back up the phone. Unlocking wipes it.
2. Unlock the bootloader. Under Settings, About phone, Software information, tap Build number seven times. Then turn on Developer options, OEM unlocking. Switch off, hold Volume Down + Bixby and plug in a USB cable, then hold Volume Up on the warning screen to unlock. This wipes the phone and trips Knox for good: no more Samsung Pay or Secure Folder. Set the phone up again and connect it to the internet. If Download mode still shows `KG STATE: Prenormal`, Odin will refuse the image with "Only official released binaries are allowed"; wait and reconnect until it doesn't.
3. Flash with Odin (Samsung's flashing tool for Windows, 3.13 or newer). Put the phone in Download mode (switched off, hold Volume Down + Bixby while plugging in the cable). Click AP and choose one of these:
   - `TempleOS-S9plus-recovery.tar` puts TempleOS in the **recovery** partition, and Android stays. Untick Auto Reboot in Odin's options and press Start. When Odin shows PASS, hold Volume Down + Power until the screen goes dark, then at once hold Volume Up + Bixby + Power until TempleOS appears. If Android starts first, stock firmware can put its own recovery back and you have to flash again.
   - `TempleOS-S9plus-boot.tar` puts TempleOS in the **boot** partition. The phone then starts TempleOS whenever it is switched on, and Android doesn't start until you flash its boot image back.
4. Getting Android back: choose Download in TempleOS's power menu, or start Download mode with the keys. Then flash Samsung's firmware for your phone with Odin, or just its `boot.img` (the boot variant) or a recovery such as TWRP (the recovery variant).

Writing only the boot or recovery partition can't make the phone unusable. Download mode lives in the bootloader, which this never touches.

If something goes wrong on the phone, the screen shows where it stopped. The first lines on screen are the kernel's own; a crash shows `TempleOS kernel panic` with the registers. A photo of that screen is the best bug report.

## Building it

You need Python 3.8+, [QEMU](https://www.qemu.org/) (`qemu-system-aarch64`), and Zig as the C compiler (`pip install ziglang`).

```sh
python build.py              # build everything, test it in QEMU, write the two .tar files
python build.py --run        # try it in a QEMU window: the mouse is the finger, the PC keyboard works too
python build.py --selftest   # only the kernel's own test
```

The first run fetches Aiwnios at a fixed commit, and the official TWRP image for the S9+ for its device-tree section (hash-checked). It compiles the kernel and Aiwnios for ARM. HolyC's runtime, `HCRT2.BIN` (TempleOS's kernel, compiler, DolDoc and window manager as Aiwnios builds them), can only be compiled by running HolyC on ARM, so `build.py` boots the kernel in QEMU with Aiwnios's bootstrap compiler, which takes about 30 seconds. Then it writes the images and tests them. The phone image is 13 MB, with the 37 MB file tree compressed; the BOOT partition holds 55 MB.

The tests run the phone image's own kernel, taken back out of the boot image and loaded where the phone's bootloader loads it. Only two words of its header differ: one picks QEMU's drivers instead of the phone's, the other lets the test collect the files TempleOS wrote. They check that the desktop and keyboard appear and that the power key locks and unlocks. They type HolyC on the on-screen keyboard, break a `while(TRUE);` with Ctrl+Alt+C, and check the files the typed HolyC wrote.

## How it works

- `kernel/` is the layer under TempleOS, about 3,200 lines of C. It relocates itself, drops from EL2 if it has to, and maps memory. It answers the Linux system calls that musl (the C library) and Aiwnios make: files in RAM from a compressed tar archive in the image, memory, time, and signals, which Aiwnios uses for TempleOS's debugger and for Ctrl+Alt+C. It also draws the screen, runs the phone interface (`phoneui.c`), and holds drivers for QEMU (`qemu.c`) and the S9+ (`s9.c`). Everything runs at EL1 in one address space, like TempleOS's ring 0.
- `port/bm_aiwnios.c` replaces Aiwnios's SDL, pthreads and ptrace parts: screen updates, keyboard and mouse callbacks, sound, the one core and faults.
- `build.py` holds the build, the source changes, the boot image format and the tests. `tools/` reads the TempleOS ISO (RedSea and its `.Z` compression), names addresses in the kernel, and reads screenshots.

The S9+ facts in `kernel/s9.c`:

| | |
| --- | --- |
| Screen | the bootloader's 1440x2960 framebuffer at `0xCC000000`, kept scanning out by writing `0x1281` to DECON_F + `0x70` (as uniLoader does) |
| Buttons | GPIO: power gpa2-4, volume up gpa0-3, volume down gpa0-4, Bixby gpa0-6, all active low |
| Touchscreen | Samsung S6SY761 at I2C address `0x48` on gpp1-4/gpp1-5, driven bit by bit; interrupt on gpa1-0 |
| Timer, interrupts | ARM virtual timer at 26 MHz, GIC-400 at `0x10101000` |
| Restart, power off | PMU at `0x14060000`: INFORM2/3 then SWRESET; PS_HOLD low |
| Boot image | Android boot image, header version 0, page 2048, Samsung DTBH device-tree section |
| Load addresses | kernel at `0x80080000`; the stock device tree puts the ramdisk at `0x82000000`, so the kernel has to stay under 31.5 MB. That's why its file tree is zlib-compressed (`kernel/inflate.c` unpacks it) |

If taps land mirrored on a real phone, flip `TOUCH_FLIP_X`/`TOUCH_FLIP_Y` in `kernel/s9.c`.

## Credits

- **Terry A. Davis**, for TempleOS and HolyC.
- **nrootconauto** and contributors, for [Aiwnios](https://github.com/aiwnios/Aiwnios).
- Samsung's Exynos 9810 kernel sources as kept by [LineageOS](https://github.com/LineageOS/android_kernel_samsung_exynos9810). The mainline Linux device tree for the Galaxy S9, by Markuss Broks and Maksym Holovach. [uniLoader](https://github.com/ivoszbg/uniLoader) by Ivaylo Ivanov, for how the S9's screen is handed over. [TWRP](https://dl.twrp.me/star2lte/), whose image supplies the device-tree section. [postmarketOS](https://postmarketos.org/), for the S9+ notes.
- [musl](https://musl.libc.org/) and [Zig](https://ziglang.org/).

TempleOS and the code in this folder are public domain. The images also contain Aiwnios, argtable3, musl and parts of Zig's C library under their own licenses, in [LICENSES.txt](LICENSES.txt). The device tree inside the images comes from Samsung's GPL-2.0 kernel source.

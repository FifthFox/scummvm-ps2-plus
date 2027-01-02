# <img src="dists/ps2/scummvmm-wordmark.png" alt="ScummVMM" height="24">

<p align="center" id="logo"><img src="dists/ps2/scummvmm-logo.png" alt="ScummVMM: unofficial ScummVM port for PlayStation 2" width="800"></p>

## Upstream Attribution & Disclaimer
**This project is an independent, derivative forward-port built directly upon source code created by the [ScummVM Team](https://scummvm.org).**

Although official PlayStation 2 support in upstream ScummVM was discontinued after version `1.7.0`, the core engine code, game interpreters, and original PS2 backend belong entirely to the ScummVM developers and contributors. This repository does **not** claim original authorship over ScummVM's engines or architecture.

## Disclaimer
<img src="dists/ps2/scummvmm-wordmark.png" alt="ScummVMM" height="12"> is an **unofficial** port and is not affiliated with or endorsed by the ScummVM Team, Sony Interactive Entertainment, Lucasfilm/Disney, or any game publisher. ScummVM is © the ScummVM Team ([scummvm.org](https://scummvm.org)). PlayStation and PS2 are trademarks of Sony Interactive Entertainment. All game titles are trademarks of their respective owners. No game data is included; you must own the games you play. Licensed under the GNU GPL v3; source code is available at [github.com/FifthFox/scummvm-ps2-plus](https://github.com/FifthFox/scummvm-ps2-plus).

## Download
Get the [latest release](https://github.com/FifthFox/scummvm-ps2-plus/releases/latest). There is one build per storage device: **USB** (FAT32/exFAT), **MX4SIO** (SD card adapter in memory card slot 2) and **MMCE** (SD2PSX / MemCard PRO 2 style devices in slot 1). Each comes as a `.psu` to paste into `APPS/` on the device with uLaunchELF (it then shows up in OPL's Apps list), as a zip, or as a bare `.elf`. The release notes cover setup and controls. Build instructions and the details of the port are in [`PORTING.md`](./PORTING.md). Test results and the engine and device test plan are in [`TESTING.md`](./TESTING.md).

## What It Is
<img src="dists/ps2/scummvmm-wordmark.png" alt="ScummVMM" height="12"> (M is for Modified) is ScummVM 1.7.0, the last release with official PlayStation 2 support, brought forward to run on today's PS2 homebrew toolchain and storage devices. It is the full multi-game ScummVM: the normal launcher lets you add games, change settings and save, and the engines and games that the 1.7.0 PS2 port supported are all still there.

What's new compared with the original PS2 port:
* **Built with the current [ps2sdk](https://github.com/ps2dev/ps2sdk)**, with its newer drivers.
* **Storage:** USB drives formatted FAT32 or exFAT, MX4SIO, and MMCE devices, with one build per device. Settings can be kept next to the ELF on the device. Saves go to the memory card.
* **Star Wars: Rebel Assault I & II,** using the engine from current ScummVM.
* **Fixes to the original PS2 port,** listed in [`PORTING.md`](./PORTING.md).

### Experimental
* **Myst Masterpiece Edition** (Windows version): ScummVM 1.9.0's Myst engine and a 16-bit screen mode. Included from r5 on. Myst Island has been played on real PS2s (a fat and a slim), for about an hour at a time. On a slim, about 12 minutes of the Selenitic Age have been played too; the Stoneship, Mechanical and Channelwood Ages open there but haven't been explored yet, so save often, and testers are welcome. (`make MYST=0` builds without it.) The original 1993 Myst is not supported yet.
* **Riven:** early work, on the `riven-new` branch only (`make RIVEN=1`); not in any release. See [`TESTING.md`](./TESTING.md).

### Possible future work
These are ideas, not promises:
* **Per-game launchers:** a small launcher in each `APPS/<game>/` folder that starts <img src="dists/ps2/scummvmm-wordmark.png" alt="ScummVMM" height="12"> straight into one game. Each game would then get its own entry in OPL's Apps list, while ScummVM's launcher still handles adding games and settings.

## Copyright & Game Assets Notice
* **No Copyrighted Game Data Included:** This repository contains **zero** commercial game files, artwork, audio, or copyrighted assets. Users must supply their own legally owned game discs/files.
* **License (GNU General Public License v3):** In accordance with ScummVM's licensing terms, all source code in this repository is distributed under the **GNU General Public License v3 (GPL-3.0-or-later)**. See the [`COPYING`](./COPYING) file for full license terms. ScummVM 1.7.0's own files are "GPL v2 or later" and the Rebel Assault engine, from current ScummVM, is "GPL v3 or later", so the combined program is distributed under GPL v3.

## Acknowledgments
<img src="dists/ps2/scummvmm-wordmark.png" alt="ScummVMM" height="12"> exists only because of the work of others. Thank you to:

* **The ScummVM Team, past and present:** the developers, porters, translators, testers and community members who have built and maintained ScummVM since 2001. The full list is on the [ScummVM credits page](https://www.scummvm.org/credits/).
* **The original PlayStation 2 port:** Robert Göffringmann, who wrote the PS2 backend, and Max Lingua, who maintained it. This project carries their work forward.
* **The Rebel Assault I & II engine:** Gustavo Grieco, who wrote the engine in current ScummVM, building on the SCUMM, SMUSH and INSANE work of Pawel Kolodziejski, Eugene Sandulenko and the rest of the SCUMM team.
* **The Myst and Riven engine (Mohawk):** Bastien Bouclet, Matthew Hoops, Filippos Karapetis, Alyssa Milburn, Eugene Sandulenko, David Turner and David Fioramonti of the ScummVM Team. The PS2 adaptation here is by FifthFox, developed with Claude Code.
* **The PS2 homebrew community:** the [ps2dev](https://github.com/ps2dev) contributors behind ps2sdk, gsKit and the toolchain this port is built with, and everyone who keeps the PS2 scene alive.
* **The IOP driver developers:** every storage profile runs on drivers from [ps2sdk](https://github.com/ps2dev/ps2sdk) and its partners:
  * **Block Device Manager (BDM) and its USB, MX4SIO, i.Link and ATA drivers** (`bdm`, `usbmass_bd`, `mx4sio_bd`, `IEEE1394_bd`, `ata_bd`): Rick Gaiser (rickgaiser), with Julian Uy (uyjulian), Francisco Javier Trujillo Mata (fjtrujy), AKuHAK, DKWDRV and other ps2sdk contributors.
  * **FAT32/exFAT filesystem** (`bdmfs_fatfs`): built on [FatFs](http://elm-chan.org/fsw/ff/) by ChaN, with earlier PS2 FAT driver work by Marek Olejnik, Hermes and raipsu.
  * **MMCE (SD2PSX/MemCard PRO 2) driver** (`mmceman`): the [MMCE team](https://github.com/ps2-mmce/mmceman), including qnox32, bbsan2k and israpps.
  * **Hard drive drivers** (`ps2dev9`, `ps2hdd`, `ps2fs`): Marcus R. Brown (`ps2dev9`) and the ps2sdk contributors.
  * **USB, i.Link, memory card, controller and audio drivers** (`usbd`, `iLinkman`, `sio2man`, `mcman`, `mcserv`, `padman`, `audsrv`, `fileXio`): Julian Uy (uyjulian), sp193, jimmikaelkael (memory cards), and the ps2dev contributors over the years.
<!-- testers:begin -->
* **Testers** (Discord names, most game time first; see [TESTING.md](TESTING.md#scoreboard)): fifthfox. Thank you for the hours on real hardware.
<!-- testers:end -->

Any bugs in this port are ours, not theirs.

<img src="dists/ps2/scummvmm-wordmark.png" alt="ScummVMM" height="12"> was developed with the help of Claude Code (Anthropic).

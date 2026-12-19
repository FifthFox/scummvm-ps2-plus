# ScummVM-PS2+ & Single-Game Custom PS2 Builds

<p align="center"><img src="dists/ps2/scummvm-ps2plus-logo.png" alt="ScummVM-PS2+ logo" width="600"></p>

## Upstream Attribution & Disclaimer
**This project is an independent, derivative forward-port built directly upon source code created by the [ScummVM Team](https://scummvm.org).**

Although official PlayStation 2 support in upstream ScummVM was discontinued after version `1.7.0`, the core engine code, game interpreters, and original PS2 backend belong entirely to the ScummVM developers and contributors. This repository does **not** claim original authorship over ScummVM's engines or architecture.

## Disclaimer
ScummVM-PS2+ is an **unofficial** port and is not affiliated with or endorsed by the ScummVM Team, Sony Interactive Entertainment, Lucasfilm/Disney, or any game publisher. ScummVM is © the ScummVM Team ([scummvm.org](https://scummvm.org)). PlayStation and PS2 are trademarks of Sony Interactive Entertainment. All game titles are trademarks of their respective owners. No game data is included; you must own the games you play. Licensed under the GNU GPL v3; source code is available at [github.com/FifthFox/scummvm-ps2-plus](https://github.com/FifthFox/scummvm-ps2-plus).

## Download
Get the [latest release](https://github.com/FifthFox/scummvm-ps2-plus/releases/latest). There is one build per storage device: **USB** (FAT32/exFAT), **MX4SIO** (SD card adapter in memory card slot 2) and **MMCE** (SD2PSX / MemCard PRO 2 style devices in slot 1). Each comes as a `.psu` to paste into `APPS/` on the device with uLaunchELF (it then shows up in OPL's Apps list), as a zip, or as a bare `.elf`. The release notes cover setup and controls. Build instructions and the details of the port are in [`PORTING.md`](./PORTING.md). Test results and the engine and device test plan are in [`TESTING.md`](./TESTING.md).

## Architectural Philosophy: Single-Game Custom ELFs vs. Multi-Game Launcher
Official ScummVM is designed as a unified, multi-engine application that manages and runs dozens of adventure games from a single interface. While flexible on modern hardware, a "Swiss Army knife" build strains the PlayStation 2's strict hardware ceilings (**32 MB EE RAM** and **2 MB IOP RAM**)—especially when loading heavy video/audio streaming engines like *Star Wars: Rebel Assault* alongside multiple storage drivers.

This project takes a different approach:
1. **ScummVM-PS2+ (Reusable Source Baseline):** Forward-ports the legacy PS2 backend (`1.7.0`) to the modern `ps2sdk`, integrates updated game engine support (such as INSANE/SMUSH for *Rebel Assault 1 & 2*), and provides modular compile-time storage profiles (`USB` FAT32/exFAT, `MX4SIO`, `MMCE`, `i.Link`, `ATA/APA-Jail`, `Memory Card`, and `ISO9660`).
2. **Lean Single-Game Custom Builds (`SCUMM.ELF`):** Compiles stripped-down, single-engine binaries tailored to one specific game and one target storage device—eliminating unused engines, launcher GUI overhead, and conflicting IOP drivers to maximize available PS2 RAM and streaming performance.
3. **Preserving Attribution:** Compiled binaries retain the name `SCUMM.ELF` inside self-contained game folders (e.g., `rebel1/SCUMM.ELF` + `rebel1/game/`) to maintain clear lineage back to the ScummVM project.

## Copyright & Game Assets Notice
* **No Copyrighted Game Data Included:** This repository contains **zero** commercial game files, artwork, audio, or copyrighted assets. Users must supply their own legally owned game discs/files.
* **License (GNU General Public License v3):** In accordance with ScummVM's licensing terms, all source code in this repository is distributed under the **GNU General Public License v3 (GPL-3.0-or-later)**. See the [`COPYING`](./COPYING) file for full license terms. ScummVM 1.7.0's own files are "GPL v2 or later" and the Rebel Assault engine, from current ScummVM, is "GPL v3 or later", so the combined program is distributed under GPL v3.

## Acknowledgments
ScummVM-PS2+ exists only because of the work of others. Thank you to:

* **The ScummVM Team, past and present:** the developers, porters, translators, testers and community members who have built and maintained ScummVM since 2001. The full list is on the [ScummVM credits page](https://www.scummvm.org/credits/).
* **The original PlayStation 2 port:** Robert Göffringmann, who wrote the PS2 backend, and Max Lingua, who maintained it. This project carries their work forward.
* **The Rebel Assault I & II engine:** Gustavo Grieco, who wrote the engine in current ScummVM, building on the SCUMM, SMUSH and INSANE work of Pawel Kolodziejski, Eugene Sandulenko and the rest of the SCUMM team.
* **The PS2 homebrew community:** the [ps2dev](https://github.com/ps2dev) contributors behind ps2sdk, gsKit and the toolchain this port is built with, and everyone who keeps the PS2 scene alive.
* **The IOP driver developers:** every storage profile runs on drivers from [ps2sdk](https://github.com/ps2dev/ps2sdk) and its partners:
  * **Block Device Manager (BDM) and its USB, MX4SIO, i.Link and ATA drivers** (`bdm`, `usbmass_bd`, `mx4sio_bd`, `IEEE1394_bd`, `ata_bd`): Rick Gaiser (rickgaiser), with Julian Uy (uyjulian), Francisco Javier Trujillo Mata (fjtrujy), AKuHAK, DKWDRV and other ps2sdk contributors.
  * **FAT32/exFAT filesystem** (`bdmfs_fatfs`): built on [FatFs](http://elm-chan.org/fsw/ff/) by ChaN, with earlier PS2 FAT driver work by Marek Olejnik, Hermes and raipsu.
  * **MMCE (SD2PSX/MemCard PRO 2) driver** (`mmceman`): the [MMCE team](https://github.com/ps2-mmce/mmceman), including qnox32, bbsan2k and israpps.
  * **USB, i.Link, memory card, controller and audio drivers** (`usbd`, `iLinkman`, `sio2man`, `mcman`, `mcserv`, `padman`, `audsrv`, `fileXio`): Julian Uy (uyjulian), sp193, and the ps2dev contributors over the years.

Any bugs in this port are ours, not theirs.

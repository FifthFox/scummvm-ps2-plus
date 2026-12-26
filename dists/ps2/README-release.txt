ScummVMM @VERSION@ (@LABEL@ build)
==================================================

ScummVMM ("M is for Modified") is ScummVM 1.7.0 for the PlayStation 2,
rebuilt on the current PS2SDK, with Star Wars: Rebel Assault I & II and
(experimental) Myst Masterpiece Edition added.
It includes every engine that was in ScummVM 1.7.0 for PS2, plus the Rebel
Assault engine.

This zip contains:
  @ELF@   the program (@WHERE@)
  COPYING          the GNU General Public License, version 3
  README.txt       this file

PROF|PROFILER BUILD (FOR TESTERS)
PROF|  This build also writes a log, PROF-@DEVICE@.TXT, next to the .elf. It
PROF|  is meant for testers sending reports; players should use the normal
PROF|  SCUMM-@DEVICE@.elf, which keeps no log. At start-up it says what it
PROF|  records and asks you to agree. Answer No and it keeps no log and asks
PROF|  again next time; Yes is remembered (prof_agreed= in ScummVM.ini;
PROF|  delete that line to be asked again). The full list:
PROF|    - the date (not the time) from the console clock, and the name you pick
PROF|      for the tester list (it asks once; leave it empty to be
PROF|      anonymous; tester= in ScummVM.ini changes it)
PROF|    - console: model number, region, BIOS, MechaCon, DVD player and OSD
PROF|      versions, CPU and graphics chip revisions
PROF|    - memory cards: type, formatted or not, free space (not their
PROF|      contents)
PROF|    - IOP memory and the IOP drivers loaded
PROF|    - storage: the USB device's vendor and product IDs, partition table,
PROF|      file system and size (not its label or serial number); for
PROF|      MMCE, the device's product and firmware, card and channel numbers
PROF|    - controller type and video mode
PROF|    - the console's temperature (from the drive controller's sensor, on
PROF|      consoles that have one), at start-up and every 30 seconds
PROF|    - games: names, folder paths, files opened and their sizes,
PROF|      frame rate, file reads, free memory, how many buttons were
PROF|      pressed every 2 seconds (not which), and menu keys
PROF|    - in Myst also: where you click, the keys and buttons the game
PROF|      receives, the screens you visit and the movies played
PROF|  If it crashes or freezes, wait 20 seconds: a report appears on the TV.
PROF|  Please send a photo of it with the log.
PROF|  It does not record the console ID, the i.LINK ID or any GUID. The log
PROF|  stays on your device until you send it. Its OPL app folder is
PROF|  SCUMMVM-@DEVICE@-PROF, so it can sit beside the normal build.
PROF|
Three builds are available. They differ only in which storage driver they load:
  SCUMM-USB.elf      games on a USB drive (FAT32 or exFAT), device mass:
  SCUMM-MX4SIO.elf   games on an SD card in an MX4SIO adapter (memory card
                     slot 2), device mass:
  SCUMM-MMCE.elf     games on an SD2PSX / MemCard PRO 2 style MMCE device in
                     memory card slot 1, device mmce0:
All builds keep settings and saves on the memory card in slot 1 (mc0:).

SETUP
  1. Copy the .elf file to your device (or install the .psu into APPS/
     with uLaunchELF). Launch it with OPL, uLaunchELF or a similar launcher.
  2. Put each game in its own folder on the same device.
  3. In the ScummVMM launcher choose "Add Game..." and pick the game's folder.

MYST MASTERPIECE EDITION (EXPERIMENTAL)
  Only the Windows version of Myst Masterpiece Edition works, not the
  original 1993 Myst. You need your own copy.
  1. Copy every .DAT file and the QTW folder from the CD into one folder on
     your device (about 570 MB). The installers are not needed.
  2. Add that folder with "Add Game...".
  Myst Island works on real consoles, and part of the Selenitic Age. The
  other Ages open but have not been explored, so save often. Loading a game opens a book; click its picture to
  go to the start of the Age you saved in (on Myst Island, the library).

SEPARATE GAME LISTS PER DEVICE
  By default every build shares one game list and settings file on the
  memory card (mc0:ScummVM/ScummVM.ini). To give a device its own list, put
  an empty text file named ScummVM.ini next to the .elf on that device. The
  program then keeps its game list and settings in that file instead.
  Saves stay on the memory card (mc0:ScummVM/<game>/) either way. Without a
  memory card, saves go to a SAVES folder next to the .elf.

CONTROLS
  D-pad / left stick   Move pointer
  Cross / Circle       Left / right click
  Start                Open or close the ScummVMM menu (save, load,
                       options, return to launcher)
  Select + Start       Open the menu in any game, even one that turns
                       its own menu key off
  Triangle             Escape / skip
  Square               Enter
  L3 or R3             On-screen keyboard

  In Rebel Assault I and II:
    Left stick   steers during flights
    L1           flips the Y axis
    R1           turns dialogue text on or off
    L2           turns damage on or off, for practice

PICTURE
  Edit Game > GFX > Graphics mode (tick "Override global graphic settings"):
    Smooth   soft picture (default)
    Sharp    crisp pixels with evenly blended edges
  Options > GFX sets it for every game.

SOURCE CODE
  ScummVMM is free software under the GNU GPL v3 (see COPYING). The
  complete source code for this release is available at:
    https://github.com/FifthFox/scummvm-ps2-plus  (@SOURCE@)

ACKNOWLEDGMENTS
  ScummVM is the work of the ScummVM Team, past and present:
    https://www.scummvm.org/credits/
  Original PS2 port: Robert Goeffringmann and Max Lingua.
  Rebel Assault I & II engine: Gustavo Grieco, building on the SCUMM, SMUSH
  and INSANE work of Pawel Kolodziejski, Eugene Sandulenko and the SCUMM team.
  PS2 toolchain, ps2sdk and gsKit: the ps2dev contributors.
  IOP drivers: Rick Gaiser (BDM, USB, MX4SIO, i.Link, ATA), ChaN (FatFs),
  the MMCE team (mmceman), Julian Uy, sp193 and the ps2sdk contributors.
  Full credits are in README.md in the source repository.

DISCLAIMER
  ScummVMM is an unofficial port and is not affiliated with or endorsed
  by the ScummVM Team, Sony Interactive Entertainment, Lucasfilm/Disney, or
  any game publisher. ScummVM is (c) the ScummVM Team (scummvm.org).
  PlayStation and PS2 are trademarks of Sony Interactive Entertainment. All
  game titles are trademarks of their respective owners. No game data is
  included; you must own the games you play.

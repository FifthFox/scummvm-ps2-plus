# <img src="dists/ps2/scummvmm-wordmark.png" alt="ScummVMM" height="24"> porting log

Forward-port of the ScummVM 1.7.0 PlayStation 2 backend (`branch-1-7-0`,
base commit `c565e0d`) to the current ps2sdk / `mips64r5900el-ps2-elf` GCC 15.2
toolchain (`ps2dev-build` Docker image). Work happens on branch `ps2-plus`;
`git diff c565e0d` shows every change against upstream.

## Building

```sh
docker run --rm -v "$PWD:/src" -w /src ps2dev-build make -j6          # STORAGE=usb, all engines
docker run --rm -v "$PWD:/src" -w /src ps2dev-build make -j6 STORAGE=mx4sio
docker run --rm -v "$PWD:/src" -w /src ps2dev-build make -j6 ENGINES=scumm
docker run --rm -v "$PWD:/src" -w /src ps2dev-build make size
make STORAGE=iso ... && make iso        # ISO step runs on the host (xorriso)
```

`GNUmakefile` (picked by GNU make before the upstream `Makefile`) builds
out-of-tree in `build/<ENGINES>/` via `backends/platform/ps2/Makefile.ps2` and
copies the result to `./SCUMM.ELF`. Every STORAGE profile shares those objects;
switching profile rebuilds only the files that include `ps2plus_config.h`, plus
the embedded IRX objects.

| Variable | Values | Default |
|---|---|---|
| `STORAGE` | `usb mx4sio mmce ilink ata mc iso` | `usb` |
| `ENGINES` | `all` (1.7.0 PS2 engine list) / `scumm` | `all` |
| `MYST` | `1`: Myst Masterpiece Edition, with 16-bit game screens and libjpeg / `0`: leave them out | `1` with `ENGINES=all`, else `0` |
| `GAME_TITLE` | save/config folder fallback id; ISO volume name (`STORAGE=iso`) | `scummvm` |
| `USB_INPUT` | `1` embeds ps2mouse/ps2kbd (usb profile only) | `0` |
| `BUILDDIR`, `OUTPUT` | override object dir / ELF path; a build stops if the object dir was made with other options or from another source path | `build/<ENGINES>`, `SCUMM.ELF` |
| `DEV_CONSOLE` | `1` = debugging build (see below) | `0` |
| `PROFILE` | `1` = frame-timing log in `PROF-<DEVICE>.TXT` (see below; on in `DEV_CONSOLE` builds) | `0` |
| `FILE_CACHE` | read cache per open file, in KB; `64` = 1.7.0's cache (see "File read cache") | `512` |
| `POISON_HEAP` | `1` = fill new heap blocks with junk (testing in PCSX2, which zeroes RAM) | `0` |
| `EXIT_ELF` | ELF launched on quit, if present (also tries `mc1:`); empty = PS2 browser. `exit_elf=` in ScummVM.ini overrides it | `mc0:/BOOT/BOOT.ELF` |
| `PACK` | `1` = strip + lzma-pack `./SCUMM.ELF` with `ps2-packer`; `0` = copy unpacked | `1` |

`./SCUMM.ELF` is packed by default: 24 MB becomes about 4.5 MB, because a
loader reading 24 MB over the PS2's USB 1.1 port showed a long black screen on
real hardware. The ELF unpacks itself in RAM at boot (about 4 s), and argv[0]
is passed through. The unpacked, unstripped ELF remains in
`build/<ENGINES>/SCUMM.ELF` for `make size` and `addr2line`.

### Debugging builds (`DEV_CONSOLE=1`)
Release builds keep 1.7.0's `DISABLE_TEXT_CONSOLE` and `DISABLE_COMMAND_LINE`,
so engine `warning()`/`error()` output and command-line arguments are compiled
out. `DEV_CONSOLE=1` keeps both, routed to SIO (the PCSX2 EE console), and adds
a watchdog thread. Every 2 s it prints the progress counters and the wait state
of the main, timer and sound threads. Via `--wrap`, it also prints the creator
of the semaphore each thread blocks on and that thread's last SIF RPC (resolve
the addresses with `addr2line`). Build it in its own directory, and start a game
directly with PCSX2's `-gameargs` (PCSX2 makes the *first* token argv[0]):

```sh
docker run ... ps2dev-build make -j6 ENGINES=scumm DEV_CONSOLE=1 BUILDDIR=build/dev OUTPUT=build/dev/SCUMM-dev.ELF
PCSX2 -batch -nogui -gameargs "mass:/SCUMM.ELF -d1 --path=mass:/dott/ tentacle" -- build/dev/SCUMM-dev.ELF
```
Paths with spaces need the FAT 8.3 short name in `-gameargs`.

Dev builds also have a frame-timing profiler (`ps2prof.h`, `PS2PLUS_PROFILE`).
`PROFILE=1` adds it to a regular build for measuring on a real console. It
times with the EE's CPU cycle counter, and every 2 s it records one line in
`PROF-<DEVICE>.TXT` next to the ELF, named after the build's `STORAGE`
(`PROF-USB.TXT`, `PROF-MX4SIO.TXT`, `PROF-MMCE.TXT`). The file is written
every 30 s, on quit, and straight after any `EV` line (boot path, file
opens and failed reads, pad mode changes), so a crash still leaves the last
file opened on the card. Dev builds also
print the line to SIO, but `PROFILE=1` builds don't, because on a real console
SIO output busy-waits on the UART and would distort the timings:

```
PROF 2000ms: shown=30 (15.0 fps) skipped=0 decoded=30 (2.86 ms each) updates=30 | frame 4% read 0% (438 KB in 21 reads, 219 KB/s) update 0% idle 92% mix 1% other 1%
```

* `shown`/`skipped`/`decoded` count SMUSH video frames (Rebel Assault, and the
  SCUMM v7 videos once hooked). `updates` counts `updateScreen` calls in any
  engine.
* The percentages split the main thread's wall time, without overlaps:
  * `frame`: SMUSH parse, decode and INSANE game logic.
  * `read`: file reads, including the time spent waiting on the device.
  * `update`: screen update.
  * `idle`: `delayMillis`, the engine waiting on purpose.
  * `mix`: audio mixing, which runs in the sound thread.
  * `other`: the rest of the engine loop.

* `mem free` is free EE memory: the never-used space above the heap plus free
  blocks inside it, with its lowest value so far. `files` counts open files,
  each of which holds a `FILE_CACHE` read cache. With `FILE_CACHE=512`, PCSX2
  showed 6.8 MB free at worst in Myst ME (3 files) and 9.9 MB in RA1 chapter 8.

High `idle` means there is CPU time to spare. High `read` or growing `skipped`
together with little `idle` points at storage, and high `frame` points at CPU.
PCSX2's numbers are only a sanity check, so measure on a real console.

Profiling builds also log engine events as `EV <ms> <text>` lines (Myst ME
movie starts and ends, card changes, clicks; in `MYST=1` builds), and accept
`rebel1_debug_start_level=<chapter>` in a game's ScummVM.ini section to start
*Rebel Assault* at that chapter, which makes PCSX2 timing runs repeatable.

#### Crash and freeze screen (`ps2freeze.cpp`)

Profiler builds show a report on the TV when the program crashes, fails an
`assert()`, or the main thread shows no sign of life for 15 s: the cause, the
callers' addresses and the last log events. Ask the tester for a photo and
look the addresses up with `mips64r5900el-ps2-elf-addr2line -Cfe` in the
unstripped `<BUILDDIR>/SCUMM.ELF` of that exact build, so keep that file for
each build handed out. A `free()` of an address inside the program is skipped and
logged (`BAD FREE`, with callers). `HEAP_GUARD=1` (testing) also stops at the first double free and names both
callers. Dev builds try the screens with `dev_freeze_test=1` to `9` in
`ScummVM.ini`. PCSX2 lets misaligned and unmapped memory accesses pass, which
crash a console.

#### Machine report (`ps2sysinfo.*`, `iop/ps2info/`)

A profiler build first shows a notice of what it records
(`ps2sysinfoAskConsent()`). Until the tester agrees, nothing is measured or
written; "no" keeps the log off for that run. "Yes" is saved as
`prof_agreed=1` in `ScummVM.ini` (set it by hand for unattended test runs).
If there is no `tester=` name yet, it then asks for one (empty: `anonymous`).
Raise `kProfNoticeVersion` when the log records something new, so testers are
asked again.

After that, each run starts with `EV` lines that describe the
machine, so logs from different consoles and devices can be told apart:

* `build:` version, device build, build date; `date:` the console clock;
  `tester:` the `tester=` name from `ScummVM.ini` (`[scummvm]`), for the
  tester log in `TESTING.md` (`dists/ps2/test-log.py`).
* `console:` model name and MechaCon version (S-command 0x17, `sceCdMV`; the
  model reads "unknown" in PCSX2), BIOS version, region and date (`ROMVER`),
  DVD player and OSD versions (`rom1:DVDVER`, `rom0:OSDVER`), EE, FPU and GS
  revisions.
* `memory card slot 1/2:` card type, formatted or not, free KB (libmc).
* `video:` NTSC/PAL and mode; `pad port 1:` controller mode, pressure
  buttons, actuators (logged when the pad is ready).
* `game:` target, gameid, platform, language and path, when a game starts
  (`OSystem_PS2::engineInit`), and `game ended` when it stops
  (`engineDone`). Each PROF line also ends with `| input N`, the new button
  presses and stick pushes in those 2 s (`ps2input.cpp`), so the tester log
  can leave out stretches of more than 10 minutes with nobody playing.
* `temperature:` the MechaCon's temperature sensor at start-up, and
  `| temp 46.5C` on the PROF lines, read every 30 s (`ps2sysinfoTemperature`).
  It is S-command 0x03 with sub-command 0xEF, as ps2sdk's
  `cdvdman_152_get_temperature` sends it, sent from the EE with
  `sceCdApplySCmd` (libcdvd serializes S-commands, so the profiler thread
  can send it). The reply is a status byte and a 16-bit value whose top 14
  bits count 1/32 °C. Consoles without the sensor refuse it or answer 0 or
  0xffff; the start-up line then says "not available" and the PROF lines
  leave the field out. `dists/ps2/test-log.py temps` exports the readings
  with CPU load and game as CSV.
* The first open of each file on a FAT/exFAT device adds its fragment count
  (`USBMASS_IOCTL_GET_FRAGLIST`), since fragmented files read more slowly.
* **BDM builds** (USB, MX4SIO, iLink, ATA) embed `ps2info.irx`, built from
  `backends/platform/ps2/iop/ps2info/` by `Makefile.ps2`. It registers a
  `ps2info:` file device; opening it builds a text report with free IOP RAM,
  every loaded IOP module and its version, each block device (size, MBR or
  GPT, partition type, FAT32/exFAT, cluster size,
  read straight from the boot sector and root directory) and, in USB builds,
  each USB device's vendor:product ID. Notes for IOP code here: format with
  `prnt()` (`vsprintf` is missing from older BIOS sysclib, and `prnt` also
  calls back with markers above 255), keep big buffers off the small fileXio
  thread stack, and avoid 64-bit shifts and divisions (no libgcc).
* **MMCE builds** ask mmceman instead (`devctl` on `mmce0:`/`mmce1:`): product
  (SD2PSX, MemCard PRO2, PicoMemcard+, PicoMemcardZero), revision, protocol,
  and the current card and channel. MMCE does not expose its SD card's size
  or filesystem.

Unique IDs (console ID, i.LINK ID, GUID) are left out on purpose, so logs are
safe to share. Normal builds contain none of this.

## Storage profiles (Stage 1b)

IOP modules are embedded with `bin2c` from `$PS2SDK/iop/irx/` and executed in
this order with `SifExecModuleBuffer` after an IOP reset. Nothing is loaded
from the boot device or from `rom0:`.

Common to every profile: `iomanX fileXio sio2man mcman mcserv padman libsd audsrv`

| STORAGE | Extra modules | Game data root |
|---|---|---|
| usb | bdm bdmfs_fatfs usbd usbmass_bd | `mass:` |
| mx4sio | bdm bdmfs_fatfs mx4sio_bd | `mass:` |
| mmce | mmceman | `mmce0:` |
| ilink | bdm bdmfs_fatfs iLinkman IEEE1394_bd (plus a spin-up settle delay) | `mass:` |
| ata | poweroff ps2dev9 bdm bdmfs_fatfs ata_bd ps2hdd-bdm ps2fs | `mass:` (exFAT/FAT32), `pfs0:` |
| mc | none | `mc0:` |
| iso | cdfs | `cdfs:` |

`bdmfs_fatfs` provides both FAT32 and exFAT. Network modules were dropped from
every profile (`NO_ADAPTOR`). Module order, arguments and the required/optional
flag live in `backends/platform/ps2/Makefile.ps2` (`IRX_*`) and `irxboot.cpp`
(`s_meta`).

## Changes and why

### Toolchain and build
- `ee-*` became `mips64r5900el-ps2-elf-*`. Linking uses the SDK `linkfile` plus
  the toolchain's built-in crt0 (`$PS2SDK/ee/startup/crt0.o` no longer exists).
- **Dynamic plugins dropped.** All engines are static plugins. The ELF plugin
  loader needed crt0.o and custom linker scripts.
- C++ is built as `-std=gnu++98`. That keeps `common/c++11-compat.h` active,
  and all 1.7.0 engine code compiles without source changes under GCC 15.
- `-G0` instead of `-G2`: a 16 MB static `.text` would overflow the 64 KiB gp window.
- `engines/engines.mk` and `engines/plugins_table.h` are generated by
  `gen-engines.sh`, because `./configure` is not used. `ps2plus_config.h` is
  generated by `gen-config.sh`.
- **Fixed an inherited dependency-tracking bug.** The old `Makefile.ps2` made
  `MODULE_DIRS` recursively expanded, so only one module's `.d` files were ever
  included and header edits did not trigger rebuilds.

### ABI (silent-corruption bugs)
- The modern EE toolchain uses the **N32 ABI: `long` is 32-bit**. The old PS2
  typedefs `int64 = signed long` / `uint64 = unsigned long`, in
  `common/scummsys.h` and `backends/platform/ps2/sysdefs.h`, would have made
  them 32-bit. Both now use `long long`.
- `common/hashmap.h`: the gcc 3.2.2 ICE workaround, which skipped value-init of
  `_defaultVal`, is now limited to `__GNUC__ < 4`.

### Backend (`backends/platform/ps2/`, `backends/fs/ps2/`)
- **Audio:** SjPCM (not in the SDK) was replaced by **audsrv**. The mixer's
  interleaved S16 stereo at 48 kHz goes straight to `audsrv_play_audio()`. The
  old EE assembly L/R demux is gone.
- **CD/RTC:** the custom CoDyVDfs IOP module and the `cd.c`/`eecodyvdfs.c`
  glue were replaced by SDK `cdfs.irx` (still the `cdfs:` device) and `libcdvd`
  (`sceCdInit`, `sceCdReadClock`).
- **Keyboard:** the custom rpckbd IOP module was replaced by SDK
  `ps2kbd.irx` + `libkbd`, which has the same `PS2Kbd*` API.
- **IOP boot:** the module tables loaded from files were replaced by the
  embedded profile tables. `SifIopReset("", 0)` is followed by
  `sbv_patch_enable_lmb()` / `sbv_patch_disable_prefix_check()`. Define
  `PS2PLUS_NO_IOP_RESET` to keep a ps2link-loaded IOP.
- **fileXio vs newlib:** `fileXioInit()` normally re-routes newlib's POSIX I/O
  through fileXio. The backend runs fileXio in async `FXIO_NOWAIT` mode, so
  `asyncfio.cpp` defines the `_ps2sdk_fileXio_*` hooks as no-ops. libc
  (including `printf`) stays on its default path, and the override member of
  libfileXio is never linked.
- **Open flags (bug fix, game start failed):** callers pass newlib `<fcntl.h>`
  flags (`O_RDONLY=0`, `O_WRONLY=1`, `O_RDWR=2`, `O_APPEND=0x8`). fileXio hands
  them unchanged to iomanX drivers, which expect the IOP encoding
  (`FIO_O_RDONLY=1`, `FIO_O_WRONLY=2`, `FIO_O_RDWR=3`, `FIO_O_APPEND=0x100`).
  The legacy `<fileio.h>` defined `O_*` with the IOP values. As a result,
  `bdmfs_fatfs` opened every read-only file without `FA_READ`. The open
  succeeded, so launcher detection worked, but every read failed and games
  could not start. Saves and config writes opened read-only. `AsyncFio::open()`
  now translates the flags (`toIopOpenFlags`).
- **close/dclose results:** modern iomanX returns the closed **fd** on success,
  where the old one returned 0. The 1.7.0 checks (`res != 0`) logged false
  `fileXioDclose failed, EC 2` errors. Only `res < 0` is an error now.
- **Pad freeze (bug fix, game froze at the LucasArts logo):** `Ps2Pad`
  called `padPortClose()` mid-game. Once the pad state left STABLE, the init
  timeout compared against a stale `_padInitTime` and fired immediately. The
  current padman never answers that RPC, so the main thread blocked forever
  (found with the `DEV_CONSOLE` watchdog). The port is now never closed at
  runtime. A dropped pad just reruns mode detection when padman reports it
  stable again.
- **Saving (bug fix, "Failed to save game state"):** 1.7.0 had no default
  `savepath`. When it was unset, `Ps2SaveFileManager` used the FS root node,
  `getChild()` failed, and every save and autosave failed. The default is now
  `mc0:ScummVM/` (stored as `mc0:ScummVM/<target>/<slot>.sav`). When no usable
  (present and formatted) card exists and the ELF runs from writable media, the
  default is `<launch_dir>SAVES/`. The config falls back the same way, to
  `<launch_dir>ScummVM.ini`, so added games persist without a formatted card.
- `Ps2File::write()` buffered the whole file in a fixed 128 KB buffer with no
  bounds check, so a larger save corrupted the heap. The buffer now grows.
- **Memory card icon (bug fix, "Corrupted Data"):** `icon.sys` passed
  `"ScummVM\nFolder"` to `strcpy_sjis()`, which turns `\n` into the invalid
  SJIS code 0x8229, and put the line break at the odd byte offset 15. The two
  title lines are now converted separately, with the break at byte 14.
  `prepMC()` rewrites `icon.sys`/`scummvm.icn` on every boot whenever they
  differ, which repairs cards written by earlier builds.
- **Truncating writes:** "w" opens did not truncate, and `mcman` ignores
  `O_TRUNC` anyway, so a rewritten file that got shorter kept stale bytes.
  `Ps2File::open()` now removes the file first when `O_TRUNC` is set.
- **Quit (black screen on hardware):** `quit()` called `LoadExecPS2("")`,
  and a first fix (`LoadExecPS2()` of the exit ELF after an IOP reset) was
  still black on the Slim. Quit now launches `EXIT_ELF` (`mc0:/BOOT/BOOT.ELF`,
  then `mc1:`; any device with a loaded driver, `mass:` included) through
  ps2sdk's `LoadELFFromFile()` (`-lelf-loader`), *before* any IOP reset. The
  ELF is read with our drivers, and the loader then resets the IOP itself.
  The loader tints the screen background per stage (green: loading, blue:
  loaded, purple: starting, magenta: failed). With no exit ELF, `Exit(0)`
  returns to the PS2 browser. `exit_elf=` is read in `initBackend()`, because
  `scummvm_main()` destroys ConfMan before `quit()` runs. Dev builds accept
  `dev_autoquit=<s>` to test this headless. `quit()` also
  no longer crashes when ScummVM exits before a video mode was set
  (`_screen == NULL`).
- `logMessage()` writes to SIO (it was `dbg_printf`, compiled out in release).
- Legacy `fio*` calls removed. `rom0:ROMVER` is now read with `GetRomName()`.
- Thread status uses `ee_thread_status_t`. `__NEW_PS2SDK__` branches were
  resolved in favour of the new SDK.
- **Devices:** `PS2Device` gains `MMCE_DEV`. `USB_DEV`/`MASS_DEV` now means any
  BDM device. The parser accepts `mass0:`, `mmce0:`, `cdrom0:`, `cdfs:` and
  `hdd0:`. The FS root list adds `mmce0:` and labels `mass:` per profile.
- **argv[0]:** `detectBootPath()` strips the executable name and `;1` and
  converts `\` to `/`. `cdrom0:\X\Y.ELF;1` becomes `cdfs:/X/` and
  `hdd0:+P:pfs:/X/Y.ELF` becomes `pfs0:/X/`. With no device prefix it falls back
  to the profile's root (`mass:/`, `mmce0:/`, `cdfs:/`, `mc0:/`). A
  `ScummVM.ini` next to the ELF on writable media overrides `mc0:ScummVM/`.
- BDM devices enumerate asynchronously, so boot polls `mass0:/` for up to 5 s
  (10 s plus a 1.5 s settle on iLink).
- `sioprintf()` (boot and driver diagnostics) now writes to both EE SIO and
  stdout. PCSX2's EE console only shows SIO output.
- Platform glue files define `FORBIDDEN_SYMBOL_ALLOW_ALL`: modern newlib's
  `<sys/stat.h>`/`<fcntl.h>` pull in `<time.h>`, which clashes with
  `common/forbidden.h`.
- Removed: `iop/CoDyVDfs`, `iop/rpckbd`, `cd.*`, `eecodyvdfs.*`, `rpckbd.*`,
  `Makefile.ps2.dev`.

### File read cache (`fileio.*`)
Measured with the frame-timing log on a Slim (SCPH-70012, USB), *Rebel
Assault* chapter 8 (Imperial Walkers) skipped 16% of its frames with 1.7.0's
64 KB per-file cache: the game jumps back about 7.6 KB on every frame to
re-read 4 bytes, and the cache had already dropped that data, so each frame
cost an extra USB request. Reads averaged 22 KB and took 39% of the time,
fetching about 400 KB/s for a chapter that needs about 140 KB/s.
`FILE_CACHE=<KB>` larger than 64 changes the cache:
- It keeps up to 64 KB of already-read data, so short jumps back hit memory.
- Read-ahead adapts per file. It starts at 32 KB, doubles after 4 read-aheads
  in a row without a seek (up to 3/4 of the cache), drops back to 32 KB on a
  seek, and tops up in steps of up to 128 KB. Streaming video grows it to the
  whole cache. Myst ME's QuickTime movies, which alternate between video in
  the middle of the file and audio at its end, keep it small, so data isn't
  fetched only to be thrown away.
With `FILE_CACHE=512` the same chapter skipped 0.1% of its frames, reads took
1% of the time (about 100 KB per request), and the game was idle 78% of the
time. `FILE_CACHE=512` is the default from the release after r2;
`FILE_CACHE=64` keeps 1.7.0's behaviour exactly. Each open file holds its
own cache, so a game with many files open at once uses more memory.

### QDM2 audio in single precision (`audio/decoders/qdm2.cpp`)
The EE's FPU is single precision only, so `double` maths runs in software.
QDM2's tone synthesis called `sin()`/`cos()` on doubles for every tone of
every frame, and Myst ME's movies with QDM2 audio held the CPU at 95-98%
with 0-3 screen updates per second. It now uses `float` and `sinf`/`cosf`,
and `qdm2.o`, `fft.o`, `rdft.o` and `dct.o` are compiled with
`-fsingle-precision-constant` (`PS2PLUS_SINGLE_FLOAT` in `Makefile.ps2`).
In PCSX2 the Cyan logo movie now plays in real time (26.8 s, was 43.9 s).

### Tooltip passes the click through (`gui/gui-manager.*`)
With a pad the pointer rests on a button before Cross is pressed, so the
launcher's tooltip (opened after 1.25 s of rest) often appeared just as Start
was pressed. The press closed the tooltip, and `GuiManager::runLoop()` then
dropped the rest of that event batch (events meant for a closed dialog),
including the release: Start needed a second press. On PS2, while a tooltip is
open, a button press closes it and that press plus the rest of the batch go to
the dialog underneath. Reproduced and verified in PCSX2 with `dev_pad_keys`
(a quick tap after the tooltip opened: lost without the change, starts the
game with it).

### No duplicate config write on Start (`gui/launcher.cpp`, `base/main.cpp`)

Starting a game wrote ScummVM.ini twice with the same `lastselectedgame`
(launcher close, then `detectPlugin()`). Each rewrite is slow on a USB stick or
memory card, the likely cause of a ~2 s pause on hardware after Start. Both
now write only when the value changes; every other setting saves itself.

### Cursor palette and arrow pointer (`Gs2dScreen.*`, `systemps2.*`, `gui/gui-manager.cpp`)

The backend now supports `kFeatureCursorPalette`: the pointer has its own CLUT
instead of borrowing the game's, which made the GUI's animated crosshair change
colour and often vanish (black on black). On PS2 the GUI uses the default
white arrow with a black outline in place of that crosshair, and the Rebel
engine sets the same arrow for both games.

### Picture filters (`Gs2dScreen.*`, `DmaPipe.*`, `systemps2.*`)
- The "Graphics mode" option (GFX tab, global or per game; `gfx_mode=` in the game's section) was empty on PS2. It now picks how the game picture is enlarged: `smooth` (bilinear, as before; default) or `sharp`. This is separate from `gfx_mode` in `[PlayStation2]`, which is the TV mode.
- `sharp` has the GS enlarge the picture and pointer by whole numbers into spare video memory, unfiltered, then stretch that bilinearly, so only pixel edges are blended. The EE does no extra pixel work. If video memory is short (e.g. 576p), the vertical enlargement is reduced. Games already at 640x480 look the same as `smooth`.
- ScummVM's own menus always use bilinear.
- Checked in PCSX2 (The Dig demo and Rebel Assault; NTSC, PAL and 480p). On a slim SCPH-70012 (*Day of the Tentacle*, 448i) both cost about the same: 6.4 and 6.6 ms per screen update, up to 60 updates a second. An unfiltered `pixels` mode was tried and dropped: at 448i the tester could not tell it from `sharp` (320 pixels double exactly to 640, so they differ only vertically). The tester slightly preferred `smooth`.

### Freeze when opening a long drop-down list (`graphics/VectorRendererSpec.cpp`)
- Opening GFX > Render mode froze the console. The list is tall enough to be pushed against the bottom of the screen, and `drawBevelSquareAlg()` limited its border's size but not its position, so the last border row was written past the end of the 320x200 surface, over the next heap block. The machine crashed at the next timer tick.
- Fixed with the clamp current ScummVM uses. The bug is in the original 1.7.0. Reproduced and checked in PCSX2.

### Version

`base/internal_version.h`: `1.7.0-PS2-r5` (r1: 2026-12-18, USB only; r2:
2026-12-19, per-device builds; r3: 2026-12-21, ScummVMM name and profiler
builds; r4: 2026-12-22, Dig demo fix; r5: 2026-12-24, Myst ME). r2 dropped 1.7.0's " - PlayStation2"
suffix in `base/version.cpp`; since r3 the launcher shows `ScummVMM <version>`.

### Release packaging (r2)

Three builds, each with only its own storage driver:

```
make -j6 STORAGE=usb    BUILDDIR=build/rel-usb    OUTPUT=build/rel/SCUMM-USB.elf
make -j6 STORAGE=mx4sio BUILDDIR=build/rel-mx4sio OUTPUT=build/rel/SCUMM-MX4SIO.elf
make -j6 STORAGE=mmce   BUILDDIR=build/rel-mmce   OUTPUT=build/rel/SCUMM-MMCE.elf
```

`dists/ps2/build-release.sh` builds all three, each twice: the normal build
for players into `build/release/`, and a profiler build (`PROFILE=1`,
`SCUMM-<DEVICE>-PROF.elf`) for testers into `build/release-prof/`, each with
a `.psu` and a zip (the zip's `README.txt` comes from
`dists/ps2/README-release.txt`, whose profiler part lists everything the log
records). Only `build/release/` goes on GitHub: the profiler builds record
details of the console and storage device, so they are handed to testers on
Discord, where they can read what they are agreeing to first. A profiler
build's app folder is `SCUMMVM-<DEVICE>-PROF/` (OPL title "ScummVMM
(<DEVICE>-PROF)"), so it sits beside the normal one and keeps its own game
list. Only testers need the profiler builds.

Builds are reproducible: a rebuild of r1's source gave a byte-identical
`SCUMM.ELF`. Each is released as the bare `.elf`, a zip (`.elf`, `COPYING`,
`README.txt`) and a `.psu` made by `dists/ps2/make-psu.py`. The `.psu` holds an
OPL app folder `SCUMMVM-<DEVICE>/` (`title.cfg`, the `.elf`, `icon.sys`,
`scummvm.icn` and an empty `ScummVM.ini`) to paste into `APPS/` on the device
with uLaunchELF. The empty `ScummVM.ini` next to the `.elf` gives that device
its own game list; saves stay on `mc0:ScummVM/<game>/`.

`mx4sio_bd` cannot be smoke-tested in PCSX2: its module start busy-waits on a
SIO2 status bit that PCSX2 does not emulate, so boot stops after
`bdmfs_fatfs`. The MMCE build boots to the launcher in PCSX2 (`mmce=1`).

### Quick-tap latch (`ps2input.cpp`, `ps2pad.cpp`)
The pad is only read when `pollEvent()` runs, which can be 100 ms apart while
the GUI redraws, so a quick tap could start and end between two reads and be
lost (the first Cross on the launcher's Start button did nothing, then the
button's tooltip appeared). The 10 ms timer thread now calls
`Ps2Input::samplePad()`, which latches new presses using
`Ps2Pad::sampleButtons()` (a read that never touches the pad state machine).
`readPadLatched()` reports a latched press the main thread never saw as held
for one read, so the GUI or game still gets a down and an up event.

### ScummVM menu on Start and Select+Start (`ps2input.*`, `engines/dialogs.*`, `engines/scumm/input.cpp`)
Start sends F5, which opens ScummVM's menu, and now closes it again
(`MainMenuDialog::handleKeyDown`). Start goes out as a tap (its key-up
follows the key-down on the next poll), so a held Start does not repeat and
close the menu the moment it opens. Select+Start sends `EVENT_MAINMENU`,
which opens the menu in any engine even where a game ignores F5. Full
Throttle's scripts switch the menu key off (`VAR_MAINMENU_KEY`), which left
PS2 players no way to save, load or quit; the PS2 build always enables it
there, as upstream does for The Curse of Monkey Island.

### On-screen keyboard (`ps2osk.*`)
A pad-driven grid keyboard (controls in `README.PS2`). It draws on the
backend's printf layer (320x200, CLUT entries 8-11 of `_binaryClut`) and
sends ordinary key events, so it works in the launcher, the save dialog and
games. `OSystem_PS2` now reports `kFeatureVirtualKeyboard`: ScummVM's list
widget (save names), the Rebel Assault text screens and, on PS2 as on Tizen,
`EditTextWidget` clicks (`gui/widgets/edittext.cpp`) open it; L3/R3 open it
anywhere. Buttons held when it opens or closes are released to, or hidden
from, the game/GUI so no click is left half-finished.

Also fixed: `msgPrintf()` declared `Graphics::g_sysfont` as a font object,
but it is a pointer (`DEFINE_FONT`), so the message overlay drew from garbage
memory. It is only used when the RTC cannot be read, so it never showed up.

Dev builds: `dev_osk_open=<seconds>` in ScummVM.ini opens the keyboard,
`dev_osk_keys=<script>` replays pad presses (see `ps2input.cpp`; `P` dumps
the keyboard image to the log as `OSKDUMP` lines), and key events are
logged. `dev_pad_keys=<script>` (from `dev_pad_delay` ms) plays pad input in
any context: each 250 ms step is a button (U D L R X O T E s S, held 100 ms),
`x` (Cross for a single read: a quick tap), `w` (wait) or `@x,y;` (warp the
pointer).

## Stage 2: Rebel Assault 1 & 2 (`engines/rebel/`)

Current ScummVM plays both games inside its SCUMM engine
(`engines/scumm/insane/rebel*`, `engines/scumm/smush/rebel`, about 30k lines).
That code is built on the modern SCUMM engine (119k lines in 1.7.0, 265k now),
the 2022 digital iMUSE rewrite, macgui, `Common::Path`, `PaletteManager` and
`ManagedSurface`, so it cannot be merged into the 1.7.0 SCUMM engine piece by
piece. Upstream also removed the PS2 backend, so a rebase was not an option
either (decision, 2026-12-17: build the Rebel engine on its own).

ScummVMM therefore adds a separate engine plugin, `REBEL`
(`engines/rebel/`, game ids `rebel1` / `rebel2`), next to the unchanged 1.7.0
SCUMM engine:
- The upstream Rebel, SMUSH and NUT code is imported almost verbatim from
  `scummvm-current` (commit 6a492e54) into `namespace Rebel`, and the few hand
  edits are marked `ScummVM-PS2+` (the project's earlier name). `engines/rebel/README` lists the files.
- A slim `ScummEngine` / `ScummEngine_v7` (`scumm.h`, `scumm_v7.h`,
  `engine.cpp`) provides the ~45 members the Rebel code uses (screen, mixer,
  input, files, saves). Nothing SCUMM-script related is built.
- Missing modern APIs are shimmed for this module only (`compat.h`, which is
  force-included, and `shim/`). The module builds as `-std=gnu++14`, and the
  rest of the tree stays on `gnu++98`.
- Additive core backports: `common/events.h` (joystick/custom-action event
  fields, `clearEvents`, `purge*Events`), `common/system.h`
  (`kFeatureTouchscreen`, `lockMouse`), and `graphics/cursorman`
  (`setDefaultArrowCursor`). Existing behaviour is unchanged.
- Detection is by file layout (DOS `ASSAULT.EXE`+`OPEN/`, Mac
  `Rebel Assault [PowerPC]`+`REBEL/`, RA2 DOS `REBEL2.EXE`+`SYSTM/`). Data
  copied straight off a CD often keeps ISO 9660 `;1` suffixes
  (`O1LOGO.ANM;1`). `ScummFile::open()` accepts them, so such copies work
  as-is.
- Input: the keymapper does not exist in 1.7.0, so `ScummEngine::parseEvents`
  maps upstream's default keys to the Insane actions. On the pad, the D-pad
  pointer and Cross/Circle act as the mouse.
- Analog stick (`ps2stick.h`): during gameplay (`Insane::wantsAnalogStick()`,
  renewed every SMUSH frame, lapsing 250 ms after the last renewal) the
  backend sends the left stick as `EVENT_JOYAXIS_MOTION` instead of moving
  the pointer, and L3/R3 don't open the on-screen keyboard. Both games read
  it as upstream's gamepad axes. The pointer-speed mapping had made RA1's
  flight sections overshoot: they steer by the pointer's distance from the
  centre, so holding the stick kept adding steering. In cutscenes, menus and
  ScummVM's dialogs the stick moves the pointer as before.
- Pad buttons in both games: Start (F5) opens the ScummVM menu; Triangle
  (Esc) skips cutscenes but no longer opens the menu during gameplay. During
  gameplay L1 (`n`) flips the Y axis, R1 (`y`) toggles dialogue text, and L2
  (keypad 0) toggles damage, each with a two-second notice.
- Not supported: demos, Rebel Assault II for Mac (SCUMM Mac containers), and
  Rebel Assault II for PSX.

## Footprint (all engines, `STORAGE=usb`)

`mips64r5900el-ps2-elf-size SCUMM.ELF`: text 16,257,815 / data 352,672 /
bss 738,376 = **17.35 MB**, loaded at 0x100000. That leaves about 14.5 MB of
the 32 MB EE RAM for heap and stacks. `ENGINES=scumm`: 4.08 MB.

With the Rebel engine (Stage 3, 2026-12-17): text 16,724,319 / data 361,312 /
bss 746,568 = **17.83 MB** (+0.48 MB; the `engines/rebel` objects are 474 KB
of text). That leaves about 14 MB of EE RAM. The packed `SCUMM.ELF` is 4.69 MB.

## Verification status

- [x] Clean build, all engines, zero errors (`make clean && make`)
- [x] All 7 STORAGE profiles link. `nm` shows only each profile's `*_irx` blobs
- [x] `make iso` produces an ISO9660 image with a CRLF `SYSTEM.CNF`
- [x] PCSX2 smoke boot (2026-12-16, `STORAGE=usb ENGINES=all`, booted via
      `host:`): argv[0] gives launch dir `host:/…/scummvm-ps2-plus/`. All 12
      IRX modules loaded with `IOP=0`. RTC read OK. `Config file:
      mc0:ScummVM/ScummVM.ini`. ps2Input and the pad initialize (DS2), with no
      EE/IOP exceptions over a 20 s run. `mass0:` times out after 5 s, which is
      expected: PCSX2 emulates no USB mass storage.
- [x] Interactive check in PCSX2: launcher GUI confirmed by the user (2026-12-16)
- [x] Game start (PCSX2, USB MSD image, 2026-12-16): Day of the Tentacle (Mac CD,
      `Day of the Tentacle Data` container) detects, starts, runs its boot
      scripts and iMuse, and passes the LucasArts logo with no hang (60 s
      watchdog run, main loop advancing). Needs the complete 282,467,632-byte
      data file: a 260 MiB truncated copy fails with "Couldn't find known
      subfile inside container file".
- [x] Real PS2 Slim, USB (user, 2026-12-16): DOTT plays, with audio, pad
      controls and no graphical glitches. The autosave failed because no
      savepath was set, which is fixed above.
- [x] Autosave to `mass:/SAVES/` (PCSX2, unformatted card, `autosave_period=15`):
      `tentacle.s00` is written every 15 s and is a valid 20,953-byte gzip save
      (93,560 bytes, `SCVM` header). The game keeps running.
- [x] Re-test on the Slim (user, 2026-12-16): the packed ELF starts noticeably
      faster to the launcher and into the game. The autosave runs without the
      error dialog. During each save, the 1.7.0 "binary helix" busy animation
      (`Gs2dScreen::playAnim`, enabled by `openForSaving`) appears, as designed.
- [x] Manual save to the memory card on the Slim (user, 2026-12-16): created
      `mc0:ScummVM/` with `ScummVM.INI`, `icon.sys`, `ScummVM.icn` and
      `tentacle-mac/` holding the save.
- [x] Loading a save back in-game (Slim, user)
- [x] BIOS browser shows the `ScummVM` icon (Slim, user)
- [x] Quit from the launcher GUI launches the exit ELF (PCSX2: `exit_elf=mass:/EXIT.ELF`
      booted with `argv[0]: "mass:/EXIT.ELF"`). The browser fallback reaches `rom0:OSDSYS`.
- [x] Stage 2/3 (2026-12-17): `make clean && make` (all engines + REBEL, usb)
      gives zero errors, and all 7 STORAGE profiles link. `nm` shows the usb,
      iso (cdfs + mc only) and mx4sio IRX sets as expected.
- [x] PCSX2, DEV_CONSOLE build, `--path=mass:/rebel1/game/ rebel1` (Mac CD
      data with ISO `;1` names): detected as Mac, `InsaneRebel1` starts, fonts
      and SFX load, the LucasArts logo plays and the intro `O1OPEN.ANM`
      follows. Main, timer and sound threads keep advancing over a 60 s run
      with no exceptions. Upstream's SAUD interpreter logs "unknown
      instruction at STRK offset N" for some audio scripts (an upstream
      message; the code is unchanged).
- [x] PCSX2, release `SCUMM.ELF` (usb): all 12 IRX load with `IOP=0` and
      `mass0:` mounts.
- [ ] Rebel Assault 1 interactive: launcher detection, menus, first flight
      level, audio sync, save/load (user)
- [ ] Rebel Assault II (no data available here yet)
- [ ] Quit launches `mc0:/BOOT/BOOT.ELF` on the Slim
- [ ] Real hardware: USB (FAT32 + exFAT), MX4SIO, MMCE, iLink

## Known issues carried over from 1.7.0 (not changed yet)
- `mc0:` saves get no per-game `icon.sys`. Only `mc0:ScummVM/` has one.
- `Gs2dScreen` reads `rom0:ROMVER` for the BIOS region. PAL/NTSC
  auto-detection is unchanged.

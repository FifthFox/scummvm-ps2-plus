# <img src="dists/ps2/scummvmm-wordmark.png" alt="ScummVMM" height="24"> testing

[Scoreboard](#scoreboard) · [Where to score medals](#where-to-score-medals) · [How to take part](#how-to-take-part) · [Bugs](#bugs) · [Results log](#results-log) · [Test plan](#test-plan)

## Scoreboard

<!-- scoreboard:begin -->

| Tester | 🎮 Game fixes | ⚙️ Engine fixes | Bugs reported | Game time | Games tested |
|---|---|---|---|---|---|
| **fifthfox** | — | — | — | 15 h 29 min | Beneath a Steel Sky, Day of the Tentacle, Fate of Atlantis, Full Throttle (demo), Harry and the Haunted House (demo), Just Grandma and Me (demo), Myst, Rebel Assault I, Rebel Assault II, Riven: The Sequel to Myst, The Dig (demo) |
<!-- scoreboard:end -->

## Where to score medals

Report a bug. When it is fixed, you get a medal:

* 🎮 **Game fix:** the bug affected one game.
* ⚙️ **Engine fix:** the bug was in ScummVMM itself and could affect several
  games: menus, saving, picture, sound or storage.

Bugs that were already in the original game are logged but earn no medal.

### Games nobody has tested yet

The best place to look. Demos and freeware are on
[scummvm.org](https://www.scummvm.org/games/); the
[Phase 1 table](#phase-1-one-game-per-engine-reference-device-usb-fat32) has
the details.

<!-- open-spots:begin -->

* **Free full games:** AGI (King's Quest 1–3, Space Quest 1–2, fan games); CGE (Soltys); Draci (Dragon History); Drascula (Drascula: The Vampire Strikes Back); DreamWeb (DreamWeb); Hugo (Hugo's House of Horrors 1–3); Lure (Lure of the Temptress); Mortevielle (Mortville Manor); Queen (Flight of the Amazon Queen); TeenAgent (Teen Agent)
* **Free demos:** SCUMM v1–2 (Maniac Mansion, Zak McKracken); SCUMM v3 (Indiana Jones 3, Loom); SCUMM v4 (Monkey Island 1, Loom CD); SCUMM v8 (Curse of Monkey Island); SCUMM HE (Freddi Fish 1–4, Spy Fox 1–2, Putt-Putt, Pajama Sam); AGOS (Simon the Sorcerer 1–2, Elvira, Waxworks); AGOS2 (The Feeble Files, Puzzle Pack); Cine (Future Wars, Operation Stealth); Composer (Magic Tales); Cruise (Cruise for a Corpse); Gob (Gobliiins 1–3, Woodruff, Ween); Kyra (Kyrandia 1–3, Lands of Lore, Eye of the Beholder 1–2); MADE (Return to Zork); Mohawk (Living Books); Neverhood (The Neverhood); Parallaction (Nippon Safes Inc., The Big Red Adventure); SAGA (Inherit the Earth, I Have No Mouth); SCI (Sierra SCI0–SCI1.1: King's Quest 4–6, Space Quest 3–5, Quest for Glory 1–3); Sword1 (Broken Sword 1); Sword2 (Broken Sword 2); Tinsel (Discworld 1–2); Toltecs (3 Skulls of the Toltecs); Toon (Toonstruck); Touche (Touché: The Adventures of the Fifth Musketeer); TsAGE (Ringworld, Blue Force); Tucker (Bud Tucker in Double Trouble)
* **Needs your own copy:** Groovie (The 7th Guest)
<!-- open-spots:end -->

### Setups that need testing

* **Consoles:** any fat PS2, and the later slims, **SCPH-75000 to
  SCPH-90000**, which are the most likely to behave differently.
* **USB drives formatted exFAT:** no results yet
  ([Phase 2](#phase-2-every-device-with-storage-heavy-games)).
* **No memory card,** or the same save used on two devices
  ([targeted checks](#targeted-checks)).

## How to take part

1. Get the [latest release](https://github.com/FifthFox/scummvm-ps2-plus/releases/latest)
   for your storage device.
2. Play about 10 minutes, then save, quit to the launcher, and load the save.
   Listen for music and speech at the right speed and pitch, and watch for
   slowdown, freezes or graphics errors.
3. Tell us how it went, also if everything worked. Say what happened, and
   give the build (`SCUMM-USB.elf`, `.psu`, ...), the console model, and the
   game with its version and language. If it crashed, a photo of the screen
   helps.
4. Testers are listed by the name they give, never by their real name.

ScummVMM keeps no log and records nothing about you or your console.

## Bugs

<!-- details:begin -->

### Bug reports

| Tester | Reported | Fixed | Open | Dates | Found in |
|---|---|---|---|---|---|
| — | 0 | 0 | 0 | — | none reported yet |
<!-- details:end -->

## Results log

| Date | Tester | Build | Console | Phase / run | Game | Result | Notes |
|---|---|---|---|---|---|---|---|
| 2026-12-16 | FifthFox | r1 USB | slim SCPH-70012 | Phase 1 | Day of the Tentacle (Mac) | ✅ | saves, icon in BIOS browser |
| 2026-12-18 | FifthFox | r1 USB | — | Phase 1 | Rebel Assault I & II | ✅ | passcodes, chapter select |
| 2026-12-18 | FifthFox | r1 MX4SIO, MMCE | slim SCPH-70012 | setup | — | ✅ | boots, Add Game browses the device |
| 2026-12-19 | PCSX2 (automated) | next release, USB dev build | emulator | Phase 1 | Rebel Assault II demo (Mac) | ✅ | runs 50 s with no errors; picture not checked |
| 2026-12-19 | PCSX2 (automated) | `myst` branch, USB dev build | emulator | M1, M2 | Myst ME (Windows, English) | ✅ | 5 min: intro movies, ~20 card screens, Cinepak video, no errors; picture not checked |
| 2026-12-21 | FifthFox | r3 USB (FAT32) | slim SCPH-70012 | Phase 1 | Rebel Assault I (Mac CD), chapters 1–3 | ✅ | stick steering, on/off notices |
| 2026-12-21 | FifthFox | r3 USB (FAT32) and MMCE | slim SCPH-70012 | Phase 1, P1 (MMCE) | Rebel Assault II, chapters 1–15 | ✅ | firing while steering; dialogue notice in cutscenes; ~15 fps, at least 7.5 MB free on MMCE |
| 2026-12-21 | FifthFox | r3 MMCE | slim SCPH-70012 | Phase 1, P5 (MMCE) | Fate of Atlantis | ✅ | saved from the Start menu; MMCE paths and settings fixed |
| 2026-12-21 | FifthFox | r3 MX4SIO | slim SCPH-70012 | Phase 1 | Full Throttle demo (Mac) | ✅ | Start opens the menu; Return to Launcher; at least 5.4 MB free |
| 2026-12-21 | FifthFox | r3 MX4SIO | slim SCPH-70012 | Phase 1, P2 (MX4SIO) | Beneath a Steel Sky (CD 1.2) | ✅ | ~3 min; quit through the game's own control panel |
| 2026-12-22 | FifthFox | r3 + Dig fix (tester build) USB (FAT32) | slim SCPH-70012 | Phase 1 | The Dig demo (Mac) | ✅ | Add Game finds it (r3 and earlier did not); ~4½ min played, at least 6.9 MB free |
| 2026-12-22 | FifthFox | r4 MX4SIO | slim SCPH-70012 | Phase 1 | The Dig demo (Mac), Full Throttle demo, Beneath a Steel Sky | ✅ | Dig loads after recopying a damaged file on the card; a second Start press closes the menu; no read failures |
| 2026-12-22 | FifthFox | r4 USB (FAT32) | slim SCPH-70012 | Phase 1 | Rebel Assault I (Mac CD), chapters 1–3; Day of the Tentacle (Mac) | ✅ | chapter-end notice clears the captions; RA1 ~14.8 fps, at least 10.7 MB free; DOTT about 38 min |
| 2026-12-22 | FifthFox | `myst` branch, USB (FAT32) | slim SCPH-70012 | M1–M3 | Myst ME (Windows, English) | ❌ | 3 min; pictures right; console rebooted on quitting |
| 2026-12-23 | FifthFox | `myst` branch with the quit crash fixed, USB (FAT32) | slim SCPH-70012 | M1–M4, M6 | Myst ME (Windows, English) | partial | 14 min; quits cleanly; found the lost save, the movies in bursts and the shifted strips while saving, since fixed in PCSX2 |
| 2026-12-24 | FifthFox | `myst` branch, clean rebuild, USB (FAT32) | slim SCPH-70012 | M1–M4 | Myst ME (Windows, English) | ✅ | 11 min; intro and book movies smooth, two new saves in separate slots, one save loaded, quits cleanly |
| 2026-12-24 | FifthFox | `myst` branch, USB (FAT32) | slim SCPH-70012 | M7 | Myst ME (Windows, English) | ❌ | 5 min; crashed on entering the library elevator (out of mutexes, fixed since) |
| 2026-12-24 | PCSX2 (automated) | `myst` branch, USB dev build | emulator | M4 | Myst ME (Windows, English) | ✅ | all 202 movies played to the end; at most 30 mutexes in use, 128 available |
| 2026-12-24 | FifthFox | `myst` branch, USB (FAT32) | slim SCPH-70012 | M7 | Myst ME (Windows, English) | ✅ | 31 min on Myst Island, elevator up and down, new save, clean exit; other Ages not visited |
| 2026-12-24 | FifthFox | `myst` branch, USB (FAT32) | slim SCPH-70012 | M8 | Harry and the Haunted House demo, Just Grandma and Me demo (Windows) | ✅ | first story page opened in both, clean exit; no crash. Sound and clicks not reported yet |
| 2026-12-24 | FifthFox | `myst` branch, USB (FAT32) | slim SCPH-70012 | M7 | Myst ME (Windows, English) | ✅ | 55 min on Myst Island (59 min session), no crash; generator and breakers work, five loads, one save, clean exit; other Ages not visited |
| 2026-12-24 | FifthFox | `myst` branch, USB (FAT32) | fat SCPH-39001 | M1, M7 | Myst ME (Windows, English) | ✅ | first Myst run on a fat PS2: 20 and 23 min on Myst Island, saves and loads, both sessions exited cleanly; other Ages not visited |
| 2026-12-24 | PCSX2 (automated) | main, USB dev build | emulator | M6 | Myst ME (Windows, English) | ✅ | a save from the original Windows game, converted, loads from the memory card into the Selenitic Age; left the ship and walked four screens |
| 2026-12-24 | PCSX2 (automated) | main, USB dev build | emulator | M2, M6 | Myst ME (Windows, English) | ✅ | converted saves for Stoneship, Mechanical, Channelwood and the library load; the first screens of each Age draw correctly; only a few steps taken in each |
| 2026-12-25 | FifthFox | r5 USB (FAT32) | slim SCPH-70012 | M2, M6, M7 | Myst ME (Windows, English) | ✅ | 83 min session (about 29 min of play, the rest idle in the library), no crash, clean exit; converted saves loaded for all four other Ages; about 12 min walking through Selenitic; the static and scan lines in its flyover are part of the movie (FFmpeg decodes the same picture); stray dots in the Sorenson movies fixed since (also in ScummVM 2026.4.0, reported as [#17594](https://bugs.scummvm.org/ticket/17594)); Stoneship, Mechanical and Channelwood opened, not explored |
| 2026-12-25 | FifthFox | r5 USB (FAT32) | slim SCPH-70012 | Phase 1 | Rebel Assault II, chapter 11 | ✅ | chapter finished, on to chapter 12; about 14 fps, at least 6.6 MB free in the session; menu opens, clean exit; aiming the handgun feels right, no ship steering in this chapter |
| 2026-12-25 | FifthFox | main (Sorenson fix), USB (FAT32) | slim SCPH-70012 | M4, M6 | Myst ME (Windows, English) | ✅ | 16 min, clean exit; Selenitic flyover played twice and filmed: the picture on the TV matches the original movie frame for frame, its static included |
| 2026-12-25 | FifthFox | main (Sorenson fix), USB (FAT32) | slim SCPH-70012 | Phase 1 | Rebel Assault II, chapter 1 | ✅ | chapter finished, clean exit; ship steering feels right |
| 2026-12-26 to 27 | FifthFox | `riven-new` branch, first Riven builds (old engine), USB (FAT32) | slim SCPH-70012 | — | Riven (Mac 5-CD files, detected as Windows, English) | 🟡 | eight runs; early builds stuttered in the opening movies and one crashed while saving, both fixed; later runs had no crash: opening, Temple Island, Boiler Island, mine cart ride, Rebel Age |
| 2026-12-27 | FifthFox | `riven-new` branch (current ScummVM engine), USB (FAT32) | slim SCPH-70012 | — | Riven (same files) | ✅ | 14 min, no crash; movies smooth |
| 2026-12-27 | FifthFox | `riven-new` branch (with autosave), USB (FAT32) | slim SCPH-70012 | — | Riven (same files) | ✅ | 24 min, no crash, clean exit; saved over a slot and autosaved four times; at least 2.5 MB free; a pause of about 3 s after the first autosave, and one autosave made a movie skip for about half a second (both fixed since) |
| 2026-12-27 | FifthFox | `riven-new` branch (autosave fixes, faster USB driver), USB (FAT32) | slim SCPH-70012 | — | Riven (same files) | ✅ | 39 min on Temple Island from a new game, no crash, clean exit; seven timed autosaves without the pause or the movie skip seen before; saves intact; at least 2.6 MB free |
| 2026-12-28 | FifthFox | `riven-new` branch (autosave fixes, faster USB driver), USB (FAT32) | slim SCPH-70012 | — | Riven (same files) | ✅ | 43 min on several islands from saves 6, 10, 22, 29 and 31, no crash, clean exit; autosaves all through; nearly all movies on time, one with a gap of 5 s; at least 2.9 MB free |

## Test plan

The plan is split into three phases so that every engine and every storage
device gets tested without trying every combination (over 40 engine rows × 3
devices × several options would be hundreds of runs).

**Result codes:** ✅ works · ⚠️ works with a problem (describe it) · ❌ broken
(describe it) · — not tested. Items marked **experimental** have had
less testing than the rest (see the end of Phase 1).

## Phase 1: one game per engine (reference device: USB, FAT32)

ScummVM picks one engine for each game when it is added; no game uses two
engines. Some engines, however, contain very different code for different
games, so SCUMM is split by version below. Free test games: the ScummVM
website ([scummvm.org/games](https://www.scummvm.org/games/)) lists freeware
games and demos for most engines.

| Engine | Games it runs (examples) | Free option | What it exercises | Result | Notes |
|---|---|---|---|---|---|
| **Rebel** | Rebel Assault I, II | RA2 Mac demo (r3 or later) | SMUSH video streaming, pad aiming, passcodes | ✅ | RA1 Mac CD tested r1; Mac RA2 and its demo detected from r3 on |
| SCUMM v1–2 | Maniac Mansion, Zak McKracken | MM inside DOTT | oldest SCUMM code | — | DOTT's in-game computer runs Maniac Mansion |
| SCUMM v3 | Indiana Jones 3, Loom (floppy) | demo | 16-colour graphics | — | |
| SCUMM v4 | Monkey Island 1, Loom CD | demo | CD audio tracks (CD versions) | — | |
| SCUMM v5 | Monkey Island 2, Indiana Jones 4 | demo | iMUSE MIDI music | ✅ | Fate of Atlantis tested r3 on MMCE, incl. saving from the Start menu |
| SCUMM v6 | Day of the Tentacle, Sam & Max | demo | iMUSE, speech | ✅ | DOTT Mac tested r1 incl. saves |
| SCUMM v7 | Full Throttle, The Dig | Mac demos of both | SMUSH video, INSANE bike fights, iMUSE Digital | ✅ | Full Throttle demo r3 (MX4SIO); Dig demo needs r4 or later (USB, MX4SIO) |
| SCUMM v8 | Curse of Monkey Island | demo | 640×480, memory use | — | heaviest SCUMM game |
| SCUMM HE | Freddi Fish 1–4, Spy Fox 1–2, Putt-Putt, Pajama Sam | demos | many sounds, animation | — | Freddi Fish 5 / Spy Fox 3 need 16-bit: unsupported |
| AGI | King's Quest 1–3, Space Quest 1–2, fan games | fan games | text parser, on-screen keyboard | — | |
| AGOS | Simon the Sorcerer 1–2, Elvira, Waxworks | demo | speech | — | |
| AGOS2 | The Feeble Files, Puzzle Pack | demo | video | — | |
| CGE | Soltys | freeware | | — | |
| Cine | Future Wars, Operation Stealth | demo | | — | |
| Composer | Magic Tales | demo | | — | |
| Cruise | Cruise for a Corpse | demo | | — | |
| Draci | Dragon History | freeware | | — | |
| Drascula | Drascula: The Vampire Strikes Back | freeware | | — | |
| DreamWeb | DreamWeb | freeware | palette effects | — | |
| Gob | Gobliiins 1–3, Woodruff, Ween | demo | | — | |
| Groovie | The 7th Guest | — | full-screen video streaming | — | |
| Hugo | Hugo's House of Horrors 1–3 | freeware | | — | |
| Kyra | Kyrandia 1–3, Lands of Lore, Eye of the Beholder 1–2 | demo | AdLib music, memory use | — | |
| Lure | Lure of the Temptress | freeware | AdLib music | — | |
| MADE | Return to Zork | demo | video | — | |
| Mohawk | Living Books | demo | 640×480, many animations and sounds | — | Myst ME and Riven: experimental (below) |
| Mortevielle | Mortville Manor | freeware | | — | |
| Neverhood | The Neverhood | demo | video, memory use | — | |
| Parallaction | Nippon Safes Inc., The Big Red Adventure | demo | | — | |
| Queen | Flight of the Amazon Queen | freeware | speech, music | — | |
| SAGA | Inherit the Earth, I Have No Mouth | demo | speech | — | |
| SCI | Sierra SCI0–SCI1.1: King's Quest 4–6, Space Quest 3–5, Quest for Glory 1–3 | demos | many resource files | — | Gabriel Knight 1+ (SCI32) is not supported |
| Sky | Beneath a Steel Sky | freeware | speech and music streaming | ✅ | CD version 1.2, r3 on MX4SIO |
| Sword1 | Broken Sword 1 (original) | demo | video, speech streaming | — | not the Director's Cut |
| Sword2 | Broken Sword 2 (original) | demo | video, speech streaming | — | not the Remastered edition |
| TeenAgent | Teen Agent | freeware | | — | |
| Tinsel | Discworld 1–2 | demo | speech, memory use | — | |
| Toltecs | 3 Skulls of the Toltecs | demo | | — | |
| Toon | Toonstruck | demo | video, memory use | — | |
| Touche | Touché: The Adventures of the Fifth Musketeer | demo | | — | |
| TsAGE | Ringworld, Blue Force | demo | | — | |
| Tucker | Bud Tucker in Double Trouble | demo | | — | |

### Test copies on hand

What the tester has, mapped to the rows above. Mac and Steam copies count as
separate versions where ScummVM treats them differently.

| Row | Copy | Version | Notes |
|---|---|---|---|
| Rebel | Rebel Assault I | Mac CD | ✅ r1 |
| Rebel | Rebel Assault II | DOS (GOG) | ✅ r1 |
| Rebel | Rebel Assault II demo | Mac (LucasArts Super Sampler) | r3 or later; runs in PCSX2 |
| SCUMM v4 | Loom | Steam | also tests CD audio tracks |
| SCUMM v5 | Indiana Jones and the Fate of Atlantis | Mac CD and Steam | compare Mac and PC versions |
| SCUMM v6 | Day of the Tentacle | Mac | ✅ r1 |
| SCUMM v6 | Sam & Max Hit the Road | Mac CD | also Phase 2 probe P4 |
| SCUMM v7 | The Dig | Steam, plus Mac demo | iMUSE Digital, large data files |
| SCUMM v7 | Full Throttle demo | Mac (Super Sampler) | |
| Mohawk | Myst Masterpiece Edition | Windows CD (Myst Trilogy) | experimental build |
| Mohawk | Living Books: Stellaluna, Green Eggs and Ham, Harry and the Haunted House | being located | all three are detected by ScummVM |

Not supported, so not tested: Mortimer demo, X-Wing demo, Myst III: Exile.

Features shared by several engines, worth one check each:

| Feature | Test with | Result |
|---|---|---|
| MP3 compressed speech/music (`.so3`, `.mp3`) | any CD game compressed with scummvm-tools | — |
| Ogg Vorbis compressed audio (`.sog`, `.ogg`) | same | — |
| CD audio tracks ripped to files (`track1.mp3`...) | Monkey Island 1 CD, Loom CD | — |
| On-screen keyboard (L3/R3) | AGI or SCI text input, save names | ✅ |

### Experimental: Myst Masterpiece Edition

Included from r5 on (`make MYST=0` leaves it out). It adds a
16-bit game screen, ScummVM 1.9.0's Mohawk engine (the first release with
Myst marked supported) and libjpeg, about 650 KB in total. Original
(non-ME) Myst is not supported yet: it needs video dithering that 1.7.0's
video code lacks.

Files to copy: every `.DAT` file and the `QTW` folder from the CD (about
570 MB); the Windows installers are not needed.

| Check | What to confirm | Result |
|---|---|---|
| M1 start-up | intro movies play in sync with their sound | ✅ slim |
| M2 screens | JPEG card screens look right (colours, no tearing) | ✅ slim |
| M3 speed | time from a click to the next card; note anything over ~1 s | slim: most about 1 s, a few 3–4 s, one 9 s |
| M4 movies | in-game movies (Cinepak, Sorenson) play smoothly | ✅ slim (first island and the red and blue books) |
| M5 cursor | hand cursors show their colours and hotspots | — |
| M6 saving | save, quit, load | ✅ slim (separate slots, loading, quitting) |
| M7 memory | play 30+ minutes across several Ages without a crash | slim: 83 min session through every Age, no crash (about 29 min of play); fat: 23 min, no crash |
| M8 Living Books | the Mohawk engine changed: re-run the Mohawk row on this build | slim: two demos open, play and exit; sound and clicks to confirm |

### Experimental: Riven

Not in any release and not in `main`: it is on the `riven-new` branch and is
only built with `make RIVEN=1`. It uses the current ScummVM Riven engine,
ported to 1.7.0. Most of the game has not been played through on a PS2 yet.

It also brings its own copy of ps2sdk's USB file system driver, which finds
its place in very large files faster.

Files to copy: the `.MHK` files from all five CDs, together in one folder,
plus `Extras.MHK` and `Riven.rsrc`, which are packed in the installer. Saves go to the
memory card, or to a `Saves` folder inside the game folder if there is one.
The game saves by itself every 5 minutes and on Quit, in slot 0 ("Autosave"),
or in slot 99 if slot 0 holds a save of your own.

## Phase 2: every device with storage-heavy games

Each game here stresses storage in a different way.

- **USB: half matrix.** FAT32 and exFAT use the same USB driver and the same
  filesystem driver (FatFs), so the probes are split between them instead of
  running every probe on both. Saving (P5) runs on both, because writes are
  where the two filesystems differ most. 6 runs instead of 10.
- **MX4SIO and MMCE: full columns**, 5 runs each.
- **On a failure, expand:** run the failed probe on the other USB filesystem
  (does it follow the filesystem, or the game?), then fill in the rest of
  that column. A full matrix is only needed where something fails.

| Probe | Game | Storage load |
|---|---|---|
| P1 video streaming | Rebel Assault I | continuous large reads, timing-critical |
| P2 speech streaming | Beneath a Steel Sky (CD) or Broken Sword 1 | many short reads during play |
| P3 many files | an SCI game, e.g. King's Quest 5 | many small files, directory lookups |
| P4 large data file | Day of the Tentacle or Sam & Max | seeks within one big file |
| P5 saving | any of the above | writes to the memory card / SAVES folder |

`·` = skipped in the half matrix; run it only if the expansion rule says so.

| Probe | USB FAT32 | USB exFAT | MX4SIO (exFAT SD) | MMCE (exFAT SD) |
|---|---|---|---|---|
| P1 video streaming | ✅ (RA1, r3, r4) | — | — | ✅ (RA2, r3) |
| P2 speech streaming | — | · | ✅ (BASS CD, r3) | — |
| P3 many files | · | — | — | — |
| P4 large data file | — | · | — | — |
| P5 saving | — | — | — | ✅ (Fate of Atlantis, r3) |

Phase 2 total: 16 runs (6 USB + 5 MX4SIO + 5 MMCE).

## Phase 3: setup options (pairwise design)

Three factors:

- **Device setup:** USB FAT32, USB exFAT, MMCE (exFAT SD card), MX4SIO
  (exFAT SD card). MMCE and MX4SIO are meant for large SD cards, so they are
  tested with exFAT only; FAT32 is a USB-only choice.
- **Launch:** A = `.psu` pasted into `APPS/`, started from OPL's Apps list;
  B = `.elf` started from uLaunchELF
- **Settings:** local = `ScummVM.ini` next to the `.elf`; shared = no local
  file, so `mc0:ScummVM/ScummVM.ini` is used

Every combination would be 4 × 2 × 2 = 16 runs. The eight runs below cover
**every pair** of factor levels (a pairwise covering array): each device
setup is tried with both launch methods and both settings locations, and
each launch/settings pairing appears exactly twice. Use any quick-loading
game per run.

For USB, runs 1–4 are a **half fraction** of the 2 × 2 × 2 USB combinations
(filesystem × launch × settings): every pair of USB factor levels appears
once. If one of them fails, run the other four USB combinations (the
"fold-over") to see which factor is responsible:

| Fold-over (only after a USB failure) | Filesystem | Launch | Settings |
|---|---|---|---|
| 1b | FAT32 | A (OPL `.psu`) | shared |
| 2b | FAT32 | B (uLaunchELF) | local |
| 3b | exFAT | A (OPL `.psu`) | local |
| 4b | exFAT | B (uLaunchELF) | shared |

| Run | Device setup | Launch | Settings | Result |
|---|---|---|---|---|
| 1 | USB FAT32 | A (OPL `.psu`) | local | — |
| 2 | USB FAT32 | B (uLaunchELF) | shared | — |
| 3 | USB exFAT | A (OPL `.psu`) | shared | — |
| 4 | USB exFAT | B (uLaunchELF) | local | — |
| 5 | MMCE | A (OPL `.psu`) | local | — |
| 6 | MMCE | B (uLaunchELF) | shared | — |
| 7 | MX4SIO | A (OPL `.psu`) | shared | — |
| 8 | MX4SIO | B (uLaunchELF) | local | — |

The `.psu` already contains an empty `ScummVM.ini`. For a "shared" run with
launch A, delete it from the app folder after pasting.

Check after each run: the game list shows what you expect for that device,
a settings change survives a restart, and a save loads back.

### Targeted checks

These cases don't fit the grid, so each gets its own run:

| Check | Setup | What to confirm | Result |
|---|---|---|---|
| T1 no memory card | USB, slot 1 empty | settings and saves go next to the `.elf` (`SAVES/`) and survive a restart | — |
| T2 shared saves | same game on USB and on an SD device | a save made on one device loads on the other | — |
| T3 MMCE + MX4SIO together | MMCE in slot 1, MX4SIO in slot 2, `SCUMM-MX4SIO` | games load from the SD card; saves go to the MMCE's memory card | — |
| T4 memory card browser | after any save | the `ScummVM` folder shows its icon, not "Corrupted Data" | ✅ (r1, slim) |
| T5 fat console | SCPH-39001, any one run from Phase 3 | same result as on the slim | — |

## Background: how the plan was made

**Why the phases can be separated:** an engine only uses the storage device
through file reads and writes, so engine bugs and device bugs are largely
independent. Phase 1 checks each engine once on a reference device. Phase 2
checks each device with a few games chosen for how hard they use storage.
Phase 3 checks setup options (device, launch method, settings file) with a
small pairwise design instead of every combination, plus a few targeted
checks such as running without a memory card.

### Test hardware

All phases run on one console, a **slim SCPH-70012**. Its storage devices:
USB, MMCE (slot 1) and MX4SIO (slot 2). One check at the end repeats a run on
a **fat SCPH-39001**.

Why one console is enough: the SCPH-70012 has the original I/O processor
(IOP), USB and memory card controllers and graphics chip, like the fat
models. Its newer BIOS hardly matters, because ScummVMM resets the IOP
and loads its own drivers. The consoles most likely to behave differently
are the later slims, **SCPH-75000 to SCPH-90000** ("Deckard"), which emulate
the IOP on a PowerPC chip. Reports from those are especially welcome.

Not released yet (fat only, in the source): `STORAGE=ilink` (iLink) and
`STORAGE=ata` (internal HDD/SSD via the network adapter). The tester's iLink
drive is a large drive formatted FAT32, which adds a "large FAT32 volume"
case that USB sticks don't usually cover.

### Test order and gates

1. **Phase 1, engines** on USB FAT32, for every game available.
2. **Phases 2 and 3, devices and setup**, with the reduced matrices below.
   Expand to the full matrix only where something fails.
3. **iLink last.** The iLink build is released only after the engines pass
   Phase 1. iLink drives are mostly IDE hard drives in USB/FireWire-style
   enclosures (SSDs are rarely an option), and hard drives bring variable
   seek times, spin-up delays and manufacturer-specific power saving, which
   make failures hard to tell apart from engine bugs. With the engines known
   to work, any iLink failure can be put down to the drive or its driver.

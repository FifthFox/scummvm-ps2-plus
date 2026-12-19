# ScummVM-PS2+ test matrix

Test plan for **1.7.0-PS2-r2**. It is split into three phases so that every
engine and every storage device gets tested without trying every combination
(over 40 engine rows × 3 devices × several options would be hundreds of
runs).

**Why the phases can be separated:** an engine only uses the storage device
through file reads and writes, so engine bugs and device bugs are largely
independent. Phase 1 checks each engine once on a reference device. Phase 2
checks each device with a few games chosen for how hard they use storage.
Phase 3 checks setup options (device, launch method, settings file) with a
small pairwise design instead of every combination, plus a few targeted
checks such as running without a memory card.

**Result codes:** ✅ works · ⚠️ works with a problem (describe it) · ❌ broken
(describe it) · — not tested

**Each run:** reach gameplay, play about 10 minutes, then save, quit to the
launcher, and load the save. Listen for music and speech playing at the right
speed and pitch, and note any slowdown, freezes or graphics errors.

When reporting a result, give the build (`SCUMM-USB.elf`, `.psu`, ...), the
console model, the game, its version and language, and what happened.

## Test hardware

All phases run on one console, a **slim SCPH-70012**. Its storage devices:
USB, MMCE (slot 1) and MX4SIO (slot 2). One check at the end repeats a run on
a **fat SCPH-39001**.

Why one console is enough: the SCPH-70012 has the original I/O processor
(IOP), USB and memory card controllers and graphics chip, like the fat
models. Its newer BIOS hardly matters, because ScummVM-PS2+ resets the IOP
and loads its own drivers. The consoles most likely to behave differently
are the later slims, **SCPH-75000 to SCPH-90000** ("Deckard"), which emulate
the IOP on a PowerPC chip. Reports from those are especially welcome.

Not released yet (fat only, in the source): `STORAGE=ilink` (iLink) and
`STORAGE=ata` (internal HDD/SSD via the network adapter). The tester's iLink
drive is a large drive formatted FAT32, which adds a "large FAT32 volume"
case that USB sticks don't usually cover.

## Test order and gates

1. **Phase 1, engines** on USB FAT32, for every game available.
2. **Phases 2 and 3, devices and setup**, with the reduced matrices below.
   Expand to the full matrix only where something fails.
3. **iLink last.** The iLink build is released only after the engines pass
   Phase 1. iLink drives are mostly IDE hard drives in USB/FireWire-style
   enclosures (SSDs are rarely an option), and hard drives bring variable
   seek times, spin-up delays and manufacturer-specific power saving, which
   make failures hard to tell apart from engine bugs. With the engines known
   to work, any iLink failure can be put down to the drive or its driver.

---

## Phase 1: one game per engine (reference device: USB, FAT32)

ScummVM picks one engine for each game when it is added; no game uses two
engines. Some engines, however, contain very different code for different
games, so SCUMM is split by version below. Free test games: the ScummVM
website ([scummvm.org/games](https://www.scummvm.org/games/)) lists freeware
games and demos for most engines.

| Engine | Games it runs (examples) | Free option | What it exercises | Result | Notes |
|---|---|---|---|---|---|
| **Rebel** | Rebel Assault I, II | — | SMUSH video streaming, pad aiming, passcodes | ✅ | RA1 Mac CD tested r1 |
| SCUMM v1–2 | Maniac Mansion, Zak McKracken | MM inside DOTT | oldest SCUMM code | — | DOTT's in-game computer runs Maniac Mansion |
| SCUMM v3 | Indiana Jones 3, Loom (floppy) | demo | 16-colour graphics | — | |
| SCUMM v4 | Monkey Island 1, Loom CD | demo | CD audio tracks (CD versions) | — | |
| SCUMM v5 | Monkey Island 2, Indiana Jones 4 | demo | iMUSE MIDI music | — | |
| SCUMM v6 | Day of the Tentacle, Sam & Max | demo | iMUSE, speech | ✅ | DOTT Mac tested r1 incl. saves |
| SCUMM v7 | Full Throttle, The Dig | demo | SMUSH video, INSANE bike fights | — | |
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
| Mohawk | Living Books | demo | | — | Myst and Riven are not in this build |
| Mortevielle | Mortville Manor | freeware | | — | |
| Neverhood | The Neverhood | demo | video, memory use | — | |
| Parallaction | Nippon Safes Inc., The Big Red Adventure | demo | | — | |
| Queen | Flight of the Amazon Queen | freeware | speech, music | — | |
| SAGA | Inherit the Earth, I Have No Mouth | demo | speech | — | |
| SCI | Sierra SCI0–SCI1.1: King's Quest 4–6, Space Quest 3–5, Quest for Glory 1–3 | demos | many resource files | — | Gabriel Knight 1+ (SCI32) is not supported |
| Sky | Beneath a Steel Sky | freeware | speech and music streaming | — | |
| Sword1 | Broken Sword 1 (original) | demo | video, speech streaming | — | not the Director's Cut |
| Sword2 | Broken Sword 2 (original) | demo | video, speech streaming | — | not the Remastered edition |
| TeenAgent | Teen Agent | freeware | | — | |
| Tinsel | Discworld 1–2 | demo | speech, memory use | — | |
| Toltecs | 3 Skulls of the Toltecs | demo | | — | |
| Toon | Toonstruck | demo | video, memory use | — | |
| Touche | Touché: The Adventures of the Fifth Musketeer | demo | | — | |
| TsAGE | Ringworld, Blue Force | demo | | — | |
| Tucker | Bud Tucker in Double Trouble | demo | | — | |

Features shared by several engines, worth one check each:

| Feature | Test with | Result |
|---|---|---|
| MP3 compressed speech/music (`.so3`, `.mp3`) | any CD game compressed with scummvm-tools | — |
| Ogg Vorbis compressed audio (`.sog`, `.ogg`) | same | — |
| CD audio tracks ripped to files (`track1.mp3`...) | Monkey Island 1 CD, Loom CD | — |
| On-screen keyboard (L3/R3) | AGI or SCI text input, save names | ✅ |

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
| P1 video streaming | · | — | — | — |
| P2 speech streaming | — | · | — | — |
| P3 many files | · | — | — | — |
| P4 large data file | — | · | — | — |
| P5 saving | — | — | — | — |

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

## Results log

| Date | Tester | Build | Console | Phase / run | Game | Result | Notes |
|---|---|---|---|---|---|---|---|
| 2026-12-16 | FifthFox | r1 USB | slim SCPH-70012 | Phase 1 | Day of the Tentacle (Mac) | ✅ | saves, icon in BIOS browser |
| 2026-12-18 | FifthFox | r1 USB | — | Phase 1 | Rebel Assault I & II | ✅ | passcodes, chapter select |
| 2026-12-18 | FifthFox | r1 MX4SIO, MMCE | slim SCPH-70012 | setup | — | ✅ | boots, Add Game browses the device |

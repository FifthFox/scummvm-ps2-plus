# ScummVM-PS2+ test matrix

Test plan for **1.7.0-PS2-r2**. It is split into three phases so that every
engine and every storage device gets tested without trying every combination
(34 engines × 3 devices × several setups would be hundreds of runs).

**Why the phases can be separated:** an engine only uses the storage device
through file reads and writes, so engine bugs and device bugs are largely
independent. Phase 1 checks each engine once on a reference device. Phase 2
checks each device with a few games chosen for how hard they use storage.
Phase 3 checks setup options (launcher, settings file, memory card, console
model) with a small balanced design instead of every combination.

**Result codes:** ✅ works · ⚠️ works with a problem (describe it) · ❌ broken
(describe it) · — not tested

**Each run:** reach gameplay, play about 10 minutes, then save, quit to the
launcher, and load the save. Listen for music and speech playing at the right
speed and pitch, and note any slowdown, freezes or graphics errors.

When reporting a result, give the build (`SCUMM-USB.elf`, `.psu`, ...), the
console model, the game, its version and language, and what happened.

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

Each game here stresses storage in a different way. Run all of them on every
device (full factorial: 5 games × 4 devices = 20 runs).

| Probe | Game | Storage load |
|---|---|---|
| P1 video streaming | Rebel Assault I | continuous large reads, timing-critical |
| P2 speech streaming | Beneath a Steel Sky (CD) or Broken Sword 1 | many short reads during play |
| P3 many files | an SCI game, e.g. King's Quest 5 | many small files, directory lookups |
| P4 large data file | Day of the Tentacle or Sam & Max | seeks within one big file |
| P5 saving | any of the above | writes to the memory card / SAVES folder |

| Probe | USB FAT32 | USB exFAT | MX4SIO (SD) | MMCE (SD) |
|---|---|---|---|---|
| P1 video streaming | — | — | — | — |
| P2 speech streaming | — | — | — | — |
| P3 many files | — | — | — | — |
| P4 large data file | — | — | — | — |
| P5 saving | — | — | — | — |

## Phase 3: setup options (pairwise design)

Five setup factors would need 4 × 2 × 2 × 2 × 2 = 64 runs to try every
combination. The eight runs below cover **every pair** of factor levels at
least once (a pairwise covering array, also balanced like an orthogonal
array), which catches problems caused by any one setting or by two settings
together. Use any one game per run, ideally a quick-loading one.

Factors:
- **Device:** USB FAT32, USB exFAT, MX4SIO, MMCE
- **Launch:** A = `.psu` in `APPS/`, started from OPL's Apps list; B = `.elf` started from uLaunchELF
- **Settings:** local = `ScummVM.ini` next to the `.elf`; shared = no local file (uses `mc0:ScummVM/ScummVM.ini`)
- **Memory card:** present, or absent (saves then go to a `SAVES` folder next to the `.elf`)
- **Console:** fat (e.g. SCPH-39001) or slim (SCPH-7xxxx/9xxxx)

| Run | Device | Launch | Settings | Memory card | Console | Result |
|---|---|---|---|---|---|---|
| 1 | USB FAT32 | A (OPL `.psu`) | local | present | fat | — |
| 2 | USB FAT32 | B (uLaunchELF) | shared | absent | slim | — |
| 3 | USB exFAT | A (OPL `.psu`) | local | absent | slim | — |
| 4 | USB exFAT | B (uLaunchELF) | shared | present | fat | — |
| 5 | MX4SIO | A (OPL `.psu`) | shared | present | slim | — |
| 6 | MX4SIO | B (uLaunchELF) | local | absent | fat | — |
| 7 | MMCE | A (OPL `.psu`) | shared | absent | fat | — |
| 8 | MMCE | B (uLaunchELF) | local | present | slim | — |

Notes:
- With no memory card, the settings always go next to the `.elf`, so "shared"
  then behaves like "local". Check that games added in that run are still
  listed after a restart.
- MMCE: the device itself is the memory card in slot 1. "Absent" means no
  memory card image mounted (or a new, unformatted one), if your device allows it.
- Check after each run: the game list shows what you expect for that device,
  settings changes survive a restart, and the save loads back.

## Results log

| Date | Tester | Build | Console | Phase / run | Game | Result | Notes |
|---|---|---|---|---|---|---|---|
| 2026-12-16 | FifthFox | r1 USB | Slim | Phase 1 | Day of the Tentacle (Mac) | ✅ | saves, icon in BIOS browser |
| 2026-12-18 | FifthFox | r1 USB | — | Phase 1 | Rebel Assault I & II | ✅ | passcodes, chapter select |
| 2026-12-18 | FifthFox | r1 MX4SIO, MMCE | SCPH-39001 | Phase 2 setup | — | ✅ | boots, Add Game browses the device |

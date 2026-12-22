# Crash Team Racing for Symbian S60 3rd Edition

Native port of the PlayStation game, built from the [ctr-native](https://github.com/CTR-tools/ctr-native) decompilation (put next to this folder as `../ctr-src/ctr-native`, untouched).
The game's code is compiled for the ARM11; graphics and sound hardware are replaced by whole-number code of our own (`src/gpu.c`, `src/snd.c`), so phones without a float unit run it too.

No game data is included. It needs your own disc image (SCUS-94426, NTSC-U).

## Build
1. `tools/extract.py <disc.bin> build/data/assets`, then `tools/card.sh` makes `dist/card/Data/ctr` (349 MB)
2. `tools/art.py <title .ppm> <menu .ppm>` makes the icon and launcher pictures from screenshots of your own copy (see "Tests on the PC")
3. Put `SIGNKEY=<path of your .cer/.key without extension>` in `local.env`
4. `./build_symbian.sh` makes `dist/CTR_S60v3.sisx`, `./build_symbian.sh e6` the one for the Nokia E6

Tools: GnuPoc with GCCE 3.4.3 and the S60 3.2 SDK (`~/symbian/env.sh` sets the paths, or `SYMBIAN_ENV` in `local.env`), clang of the Android NDK (`tools/armcc.sh`). Made with ctr-native at commit abdb2a0.

## Install
1. Copy `dist/card/Data` to the root of the memory card (result: `E:\Data\ctr\assets\BIGFILE.BIG`)
2. Install the .sisx, on the memory card or the phone

## Keys (all can be changed in the launcher)
| | |
|---|---|
| D-pad | steer, menus |
| S or OK | gas, accept (X) |
| Z | brake (Square) |
| D / W | hop, slide, boost (R1 / L1) |
| E or Enter | weapon (Circle) |
| Q or right soft key | back, look behind (Triangle) |
| left soft key or P | pause (Start) |
| A / F | camera (L2 / R2) |
| Call or H | FPS display, volume keys: volume |

## Left out
The scrapbook film (TEST.STR), games for two to four players (one pad only), vibration.

## When something goes wrong
`Data\ctr\log.txt` (speed every 64 pictures) and `Data\ctr\crash.txt` (after a crash or a standstill). Addresses belong to `dist/maps`.

## Tests on the PC
`pc/mk.sh` + `pc/run.sh <script> <out>` (32 bit Linux build, pictures to .ppm; env LEV track, MODE, AUTO, BOT laps, WAV), `pc/arm.sh` + `pc/prof.sh <track>` (phone code on an ARM11 model, cost per function).

## 0.2
- Music: the sequencer (60 ticks a second) runs in the sound thread and is counted in samples; before, it came in bursts with the pictures. Notes use the SPU's four point curve.
- Speed: `s_tex` is a cache friendly copy of VRAM for texture reads (`texSync` after every write); `box_0` / `box_1` are assembler loops for opaque triangles up to 64 x 64.
- A late picture no longer waits for the next vertical blank; the game's clock (`GetRCnt`) runs on between blanks.
- Screen: a 32 bit bitmap is timed as a third way during the first 90 pictures ("screen:" line in log.txt).
- PC test: `FT=<us>` makes every picture slower, to test at the phone's speed.

## 0.3
- Volume keys through RemCon (`MrccatoCommand`): on the E72 they are not window server keys. Below 80 % the samples themselves are scaled; the setting is kept in ctr.cfg and shown as a bar for a moment.

## 0.4
- Key Settings: "Macro: left/right + nitro" (N, M). One key held = gas, steer, hop, slide and the three boosts timed on the turbo meter (`macro` in src/u_game.c, once per picture).
- Launcher page Cheats: the game's own cheat flags (`g_optCheat`) and unlocks (`g_optUnlock`), set again for every picture. Unlocked things stay in a save made with them.
- ctr.cfg has a new layout; files of 0.1 to 0.3 are taken over.
- PC test: `CHEAT=<hex>`, `UNLOCK=<1|2|3>`; script buttons 10000 / 20000 are the macros.

## 1.0
- Launcher row Volume, 0 to 100 (left / right; OK goes up and starts again at OFF), for phones without volume keys. At 0 no sound stream is opened. It replaces Sound ON / OFF.
- `./build_symbian.sh e6` -> `dist/CTR_E6_640x480.sisx` for the Nokia E6: macro E6, Symbian^3 product IDs, same UID and data. Rendering stays at 320x240 or less, `ct_show` stretches it to 640x480. No CDirectScreenBitmap (scdv.lib); 16 and 32 bit bitmaps are timed. No soft keys: P = pause, Q / Backspace = back. The launcher also works by touch.
- Fixed: saving said "memory card full". The save folder was a relative name, which Symbian cannot open; it is now `<data folder>/memcards/slot0`. pc/run.c refuses relative names like the phone does.

## License
GPL-3.0, like ctr-native. Crash Team Racing belongs to its owners; this is an unofficial project without any game files.

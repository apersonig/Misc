# WARNING: Besides the underlying base used for this project, every new feature added was made entirely with Deepseek.
# Kingdom Hearts Re:coded for PS Vita

This repository holds the native PS Vita port of *Kingdom Hearts Re:coded*
(European Nintendo DS release), in [kh-re-coded-vita/](kh-re-coded-vita/).

The port recompiles the ARM9 game code for the PS Vita. It provides a
compatibility layer for DS graphics, audio, input, and cartridge access.
vitaGL draws the graphics on the Vita GPU. The port reads game data from your
own cartridge dump at runtime. No game data or game code is stored in this
repository.

## Current version: 1.0

Version 1.0.0 fixes a bug in the data mod loader. In 0.9.0, the loader created
its file lock already locked. The first read of a modded file then blocked
forever. This caused two problems when a mod replaced menu text:

- The title screen stayed in English.
- The Avatar menu (save select) showed a black screen.

Version 1.0.0 creates the lock unlocked. Modded files now load, and the title
text and Avatar menu work with data mods.

## Install on PS Vita

1. Use a PS Vita with homebrew enabled and VitaShell. Set up the shader
   compiler (`libshacccg.suprx`). Follow the
   [vitaGL setup instructions](https://github.com/Rinnegatamante/vitaGL#prerequisites).
2. Copy `recoded_v1.0.0.vpk` to the Vita over USB or FTP. Open the file in
   VitaShell to install it.
3. Create `ux0:data/khrecoded/`. Copy your own European Nintendo DS dump into
   it as `coded.nds`. The cartridge code is `BK9P`. The reference dump has
   SHA-1 `b9d45dcd654265fc7b8ba83f1bb3c15f011d6acf`. The port also accepts an
   alternate full EU `BK9P` dump with SHA-1
   `d04ed82a54a8f52f1f1b66705ba472a61fc794df`.
4. Launch **Kingdom Hearts RE:CODED - VITA REMIX** from the LiveArea bubble.
   Press **L + R + Select** to open the Port Menu.

With the default controls, use the left stick to move and the right stick to
turn the camera. Tap **R** to lock onto or release a target. Flick the right
stick left or right while locked on to switch targets. You can change
**Lock-on controls** and **Button icons** under **Gameplay** in the Port Menu.
Restart the game after changing the icon style.

## Main features

- **60 Hz drawing option:** in **Video** > **3D frame rate**, select
  **60 (interpolated)** to draw in-between 3D frames at 60 Hz. Game logic,
  timers, and 2D screens stay at 30 FPS.
- **Data mods:** load replacement data files from `ux0:data/khrecoded/mods/`.
  Each mod is one folder with an optional `mod.txt` and a `rom/` folder that
  mirrors the game file paths. Mods load in folder-name order. Turn mods on or
  off with **System** > **Mod support**, and see load order and conflicts with
  **System** > **View mods**. Code mods (overlays) are not supported. The
  loader never writes to `coded.nds`.
- **Local Tag cards:** in **Gameplay** > **Local Tag cards**, turn on
  **On (90 cards)** for one-Vita Tag Mode without Wi-Fi. The port fills the
  profile history with 90 local cards through the game's normal routines. The
  Avatar Sector has 100 floors with this history.
- **Optional Steam cutscenes:** use the
  [Steam extractor](https://github.com/ggdrn/khdays-steam-extractor#extract-recoded)
  with your own copy of *KINGDOM HEARTS HD 1.5+2.5 ReMIX* to extract HD videos
  to `ux0:data/khrecoded/movie/`. The Port Menu has an **HD Theater** for the
  full 74-clip catalog.
- **Setup checks and logs:** at boot the port checks the ROM, the data folder
  and its write access, the shader compiler, and `config.ini`. Missing required
  items show a text screen with the fix and exit before video starts. Open
  **System** > **Setup check** to see the status.
- **Crash reports:** a crash shows a text screen with the fault address,
  registers, and loaded overlays. This needs the optional `kubridge` kernel
  plugin. Logs are in `ux0:data/khrecoded/logs/`. Use **System** > **Export
  logs** to combine the previous and current logs there.
- **Save safety:** saves use temporary files and keep `coded.sav.old` for
  recovery. Use **System** > **Backup save** and **Restore save** to copy
  `coded.sav` to `coded.sav.bak` and back.

## Test mod for the 1.0.0 fix

`MenuTest.zip` is a small test mod. Unzip it to `ux0:data/khrecoded/mods/` so
the folder is `ux0:data/khrecoded/mods/MenuTest`. It replaces the title text,
the pause menu text, and the save-select text with French text. Restart the
game, then check that the title screen is in French and that the Avatar menu
opens.

## Repository layout

- [kh-re-coded-vita/](kh-re-coded-vita/) — the port source, build scripts,
  docs, and release notes. See its [README](kh-re-coded-vita/README.md) for the
  build steps and host checks.
- [kh-re-coded-vita/docs/releases/](kh-re-coded-vita/docs/releases/) — release
  notes for each version.

## Build the VPK

Install Python 3, Ninja, and VitaSDK with `VITASDK` set. From
`kh-re-coded-vita/`, place your `coded.nds` one directory above it and run:

```sh
git clone https://github.com/kh-recoded-decomp/kh-recoded-decomp.git ../kh-recoded-decomp
python3 tools/setup_decomp.py
python3 tools/build_vpk.py --full --no-bump
```

Find the VPK in `build/VPK/`.

## Credits

- **galetote** — PS Vita port.
- **khdays-vita contributors** — base port platform, tests, and tools.
- **kh-recoded-decomp contributors**, including
  [@Yokimitsuro](https://github.com/Yokimitsuro) and
  [@ricky074game](https://github.com/ricky074game) — Re:coded decompilation.
- [@Rinnegatamante](https://github.com/Rinnegatamante) — vitaGL and vitaShaRK.
- **bythos14** — SceShaccCgExt and kubridge.
- [TheOfficialFloW](https://github.com/TheOfficialFloW) — kubridge and taiHEN.
- [yifanlu](https://github.com/yifanlu) — taiHEN.
- [@vitasdk](https://github.com/vitasdk) and contributors — VitaSDK, toolchain,
  and mathneon.
- **Sean Barrett** and contributors — stb_image.
- [ggdrn](https://github.com/ggdrn) — Steam cutscene extractor.

## Licenses

This repository does not use one license for all files. Each part keeps its
own terms:

- **Port source (`kh-re-coded-vita/`):** parts are derived from khdays-vita and
  keep their original notices. See
  [kh-re-coded-vita/THIRD_PARTY_NOTICES.md](kh-re-coded-vita/THIRD_PARTY_NOTICES.md)
  for where each part came from. No new license is assigned to inherited code.
- **Re:coded decompilation (separate dependency, not stored here):** root MIT
  License, Copyright (c) 2026 kh-recoded-decomp contributors. The European tree
  is CC0 1.0 Universal. See the decompilation's `LICENSE`, `eu/LICENSE`, and
  `eu/THIRD_PARTY_NOTICES.md`.
- **vitaGL:** LGPL-3.0.
- **vitaShaRK:** LGPL-3.0.
- **SceShaccCgExt:** LGPL-2.1.
- **taiHEN:** MIT.
- **kubridge, mathneon:** see their upstream projects for license terms.
- **VitaSDK and toolchain:** MIT.
- **stb_image:** dual license, MIT or public domain (Unlicense). The license
  text is in `kh-re-coded-vita/platform/compat/stb_image.h`.
- **Game content and trademarks:** *Kingdom Hearts Re:coded* belongs to Square
  Enix and Disney. This repository and its releases do not include game data,
  game code, ROM dumps, or Sony system modules. You must supply your own dump.

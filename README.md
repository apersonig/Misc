# WARNING: Besides the underlying base used for this project, every new feature added was made entirely with Deepseek.
# Kingdom Hearts Re:coded for PS Vita

This repository holds the native PS Vita port of *Kingdom Hearts Re:coded*
(European Nintendo DS release), in [kh-re-coded-vita/](kh-re-coded-vita/).

The port recompiles the ARM9 game code for the PS Vita. It provides a
compatibility layer for DS graphics, audio, input, and cartridge access.
vitaGL draws the graphics on the Vita GPU. The port reads game data from your
own cartridge dump at runtime. No game data or game code is stored in this
repository.

## Current version: 1.0.1

Version 1.0.1 accepts any full 256 MiB European (`BK9P`) `coded.nds` dump. It
checks the file size and the game code only. It accepts any SHA-1 hash.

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
2. Copy `recoded_v1.0.1.vpk` to the Vita over USB or FTP. Open the file in
   VitaShell to install it.
3. Create `ux0:data/khrecoded/`. Copy your own full European Nintendo DS dump
   (256 MiB) into it as `coded.nds`. The cartridge code is `BK9P`. The port
   checks the file size and the game code. It accepts the dump with any SHA-1
   hash.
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
  and its write access, the shader compiler, and `config.ini`. The ROM check
  needs a full 256 MiB `BK9P` file. It does not check the SHA-1 hash. Missing
  required items show a text screen with the fix and exit before video starts.
  Open **System** > **Setup check** to see the status.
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
  See [Code used from the Re:coded decompilation](#code-used-from-the-recoded-decompilation)
  for the exact files and parts used.
- [@Rinnegatamante](https://github.com/Rinnegatamante) — vitaGL and vitaShaRK.
- **bythos14** — SceShaccCgExt and kubridge.
- [TheOfficialFloW](https://github.com/TheOfficialFloW) — kubridge and taiHEN.
- [yifanlu](https://github.com/yifanlu) — taiHEN.
- [@vitasdk](https://github.com/vitasdk) and contributors — VitaSDK, toolchain,
  and mathneon.
- **Sean Barrett** and contributors — stb_image.
- [ggdrn](https://github.com/ggdrn) — Steam cutscene extractor.

## Code used from the Re:coded decompilation

The base decompilation is
[kh-recoded-decomp/kh-recoded-decomp](https://github.com/kh-recoded-decomp/kh-recoded-decomp).
It is a separate project. This repository does not store its source or any game
code.

### Compiled game code (not stored in this repository)

- **Source:** the EU (`BK9P`) tree of `kh-recoded-decomp`, pinned in
  `DECOMP_COMMIT` to commit `9ea79d1353b6a9a72c6f71f31d6f399e471b836c`.
  `tools/setup_decomp.py` exports that commit from the local
  `../kh-recoded-decomp` checkout with `git archive` into `build/decomp`, which
  Git ignores.
- **Used in the VPK:** all compiled game code. This is the ARM9 main code, ITCM
  entry points, the 105 overlays, and the reconstructed data, including DTCM
  data. The linked build has 108 modules.
- **Calls from port code:** the port calls decomp routines directly.
  `NitroMain` is the decomp `main` renamed. `OSi_RescheduleThread` (the
  scheduler choice) is compiled from the decomp. The game loop, overlay loading,
  file loading, menu states, saves, and Tag Mode run decomp routines.
- **Changes:** build tools write changed copies of decomp files to
  `build/native/adapted`. The `build/decomp` copy stays unchanged.

### Port files that use decomp definitions

All paths are under `kh-re-coded-vita/platform/compat/recoded/` unless noted.
These files are port-written adapters. They hold type layouts, constants,
macros, and small helpers that use definitions recovered from the EU decomp
tree (CC0). Only the decomp-derived definitions keep CC0 1.0. The game
functions they describe stay in the decomp.

| File | Part used from the decomp |
| --- | --- |
| `../kh_hw_map.h` | `KH_HW` address map used by decomp sources under `PLATFORM_VITA`, declared by the decomp's `include/nitro/kh_hw.h`. |
| `abi.h` | `OS_RestoreInterrupts` declarations and the `eu/libs/nitro/os/os_interrupt_state.h` return shape. |
| `nitro/types.h` | Base Nitro types from EU `nitro/types.h`, with DS 4-byte alignment for `u64` and `s64`. |
| `nitro/os.h` | `OSIrqFunction` and the IRQ callback layout from `include/nitro/os.h`. |
| `nitro/hw.h` | `REG_BG0CNT_ADDR` to `REG_BG3CNT_ADDR` and `REG_POWCNT_ADDR` from `include/nitro/hw.h`, plus DIV/SQRT register views. |
| `nitro/kh_hw.h` | `KH_GX_CMD` wrapper for GX register stores in adapted decomp sources, declared in the decomp's `include/nitro/kh_hw.h`. |
| `nitro/pm_sync_view.h` | `PMCallback`, `PMLCDTarget`, backlight, and LED types from `include/nitro/spi.h` and `eu/libs/nitro/spi/pm_power_internal.h`. |
| `nitro/recoded_ctrdg_boot.h` | Boot and cartridge constants from `include/nitro/hw.h` and `include/nitro/ctrdg.h`. |
| `nnsys/animation_view.h` | Animation cell types from `include/nnsys/g2d.h` and the reconstructed `SetAnimCtrlCurrentFrameImpl_` body. |
| `nnsys/archive_view.h` | Sound-archive read-only views from EU `libs/nns/snd/sndarc_internal.h`. |
| `nnsys/background_view.h` | Background and GX enum values from `include/nitro/gx.h` and `include/nnsys/g2d.h`. |
| `nnsys/font_binary_view.h` | Font binary file and block layout from `include/nnsys/g2d.h`. |
| `nnsys/frame_vram_view.h` | `NNSGfdFrmPlttVramManager` layout and debug callback declaration from `include/nnsys/gfd.h` and the EU frame VRAM manager. |
| `nnsys/g2d.h` | `NNSG2dCharaColorMode`, `NNSG2dGlyph`, and `NNSiG2dCharCanvasVTable` from `include/nnsys/g2d.h`. |
| `nnsys/gfd.h` | `NNSGfdVramTransferTask` and `NNSGfdVramTransferTaskQueue` from `include/nnsys/gfd.h`, also present in Days. |
| `nnsys/sound_loader_view.h` | Sound-archive loader constants from EU `libs/nns/snd/sndarc_loader_internal.h`. |
| `runtime/fx_mul.c` | `FX_MUL` fixed-point multiply, matching `include/nitro/fx.h`. |
| `runtime/sdk_heap.c` | `NNSFndAllocator` layout from `include/nnsys/fnd.h` and the two SDK heap allocator calls from EU `libs/nns/fnd/calls/AllocatorAllocForSDKHeap.c`. |

The scripts below rewrite generated copies only. They contain no decomp code.
Each rule was checked against EU machine code or ABI checks:

- `tools/prepare_native_abi.py` creates the include overrides.
- `tools/portable_rewrites.py` converts CodeWarrior syntax (`define_section`,
  address-of results, MSL pointer steps, bitfields) for GCC.
- `tools/graphics_rewrites.py` applies the GX command and VRAM sync pass
  adapted from Days.
- `tools/arity_fixes.py`, `tools/zero_arg_fixes.py`, and
  `tools/float_abi_fixes.py` restore arguments that mwcc passed in registers or
  classes that differ from the Vita ABI.
- `tools/pointer_fixes.py` fixes raw DS addresses and packed handles.
- `tools/overlay_target_fixes.py` and `tools/ovdisp.py` fix calls to addresses
  shared by several overlays.
- `tools/dsprot_rewrites.py` adapts the EU ov104 call entries and cartridge
  reads.
- `tools/reviewed_source_fixes.py` applies the reviewed fixes together.
- `tools/native_data_order.py` and `tools/native_data_alias.py` set data order
  and data aliases during the link.

### Not from the Re:coded decompilation

- `platform/compat/recoded/nnsys/fnd.h` is reused from
  `khdays-decomp/include/nnsys/fnd.h` (CC0), not from the Re:coded decomp.
- `platform/compat/stb_image.h` is stb_image, not from the game.
- The `platform/` runtime, graphics, audio, input, file-system, card, backup,
  save, mod, menu, and crash code comes from khdays-vita and port work.
  `platform/audio/snd7.c` follows the NitroSDK ARM7 sound driver, not Re:coded
  game code.
- `platform/nitro/asm_replacements.c` and the other backend replacements are
  native C written for the port for library routines that the decomp keeps as
  CodeWarrior assembly.
- `reference/days/` comes from khdays-vita.
- Port menus, mods, Local Tag cards, setup checks, save safety, logs, and crash
  reports are port features. They call decomp routines where needed.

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

# PS Vita bounty terms

Target: **Kingdom Hearts Re:coded** (European `BK9P` dump). The linked bounty
page names Re:coded; it does not list a separate "Reloaded" project.

| Bounty term | Implementation in this tree |
| --- | --- |
| Native PS Vita port | Continues the existing native port `ggdrn/kh-re-coded-vita` 0.8.0: ARM9 decompilation compiled for Vita, vitaGL rendering, and reads the user's own `coded.nds` at runtime. No game data is included. |
| 60 FPS if possible | Existing optional **3D frame rate** 60 (interpolated) mode. It interpolates 3D frames at 60 Hz; game logic and timers stay at 30 FPS. This is not full 60 FPS game logic. |
| 100-floor Avatar Sector | New **Local Tag cards** option (`avatar_local_tags = 1`). One confirm fills the game's 90-card profile history with unique local cards through the normal `DispatchContextCommand(0x80000001)` path and runs the normal per-card bonus and counter updates. 90 received cards are the game's limit for the Avatar Sector's 100 floors (first floor, 90 card floors, nine special floors). Each Tag session uses new card keys. Not tested on PS Vita hardware here. |
| Mod support | Runtime data-file mod loader (`platform/core/mod.c`). Mods live in `ux0:data/khrecoded/mods/<mod>/rom/`; NitroFS paths are redirected by patching FAT entries to virtual ROM ranges and serving bytes from mod files. **System** > **View mods** shows load order, metadata, skipped files, and overlap conflict warnings. Overlay/code replacement is not supported because overlays are statically linked and have no safe isolation. |
| AI use allowed | Used. |

## What was checked in this workspace

- Host tests pass:
  - `tools/config_test/run.sh` (config keys, defaults, validation, persistence,
    and bad-line counting)
  - `tools/mod_test/run.sh` (mod scan order, `mod.txt`, disabled folders,
    overlay and unknown-file rejection, duplicate overrides, FAT patch values,
    virtual reads, config off, mod list metadata, and conflict reporting)
  - `tools/avatar_test/run.sh` (90 valid cards under mirrored checks, unique keys
    and icon frames over two sessions, history fill with 1-3 local slots, mixed
    remote cards, old-history replacement)
  - `tools/avatar_lan_test/run.sh` (real `avatar_lan.c` with a stubbed Tag panel:
    busy retry, rejected-card skip, first and second session, remote-filled
    slots, no-panel-context fill, per-card bonus/counter calls, card and
    selection restore, option off and no base card)
  - `tools/romfs_test/run.sh` (real `romfs.c` with synthetic FNT/FAT/OVT: path
    lookup, overlay flags, virtual overrides keep the original FAT snapshot)
- Generated cards for two sessions (180 cards) and the edge serials pass the
  real decompilation's `IsPlayerCardValid_020736e0` and
  `GetPackedFieldValue_02069504` code in a host build against `kh-recoded-decomp`.
- With VitaSDK (GCC 15.2.0), these changed/new files compile without errors for
  ARM: `platform/core/{mod,rom,config,portmenu,fault,log,main,save_file,setup,textscreen}.c`,
  `platform/hw/{avatar_local,avatar_lan,game}.c`,
  `platform/nitro/{backup,overlay,romfs}.c`.
- `python3 configure_vita.py && ninja` builds the diagnostic VPK (no game code)
  with the new platform files.
- A full game VPK (`build/VPK/recoded_v0.9.0.vpk`, 2,405,927 bytes, SHA-256
  `8eee7da2d5d6b39b91d95e01c50358a0fa8e074c476cf6a2b26fe746054302b1`)
  was built with a user-supplied full EU `BK9P` dump (SHA-1
  `d04ed82a54a8f52f1f1b66705ba472a61fc794df`, size 268,435,456 bytes, valid
  header CRC). Its metadata matches the decompilation: 108 modules, 105
  overlays, and 5 constructors. The compile had 11,857 compiled units, 0
  failures, and 0 backend errors. The link left 0 original symbols unresolved.
  `tools/check_elf.py` passed on the final ELF, including interior data view
  checks for all 11 sine-table views (and a non-zero expected count) and the
  other linked data aliases.
  `tools/event_trigger_test/run.py` passed and verified the packaged `eboot.bin`.
  `tools/boot_emu/run.py` reached `NitroMain` with the earlier build of this
  dump and stopped at the instruction budget without an invalid access.
- `tools/inspect_rom.py` inspects any file with valid NitroFS header regions.
  The port's ROM loader accepts any `coded.nds` file, with no size, game code,
  or hash check.

## What was not checked

- No PS Vita or PS TV is available here, so game boot, rendering, audio, the 60
  FPS mode, Tag Mode UI, save/persistence, and Avatar Sector floors were not
  tested on hardware. The new boot setup/config warning screens, crash screen,
  log export, save backup/restore, and mod list/setup views were not viewed on
  a Vita. The crash screen needs the optional `kubridge` plugin.
- The full game VPK was built with the alternate dump, not the clean reference
  dump the decompilation was matched against. The clean-reference-dump build
  comparison was not run because that dump is not in this workspace. The exact
  differences in the alternate dump were not identified, and the game only ran
  in the host boot emulator up to `NitroMain`.
- Crash-safe save rotation and recovery and save backup/restore were checked by
  compilation and code review, not by cutting power on a Vita or running a
  suspend/resume test.
- The 100-floor result depends on the game's existing Avatar Sector rule; the
  host test checks the 90-card history fill, not the floor list on a Vita.

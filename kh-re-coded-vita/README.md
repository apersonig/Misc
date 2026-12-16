# Kingdom Hearts Re:coded for PS Vita

An experimental native PS Vita port of the European Nintendo DS release. It
recompiles the ARM9 game code from the Re:coded decompilation for Vita and
provides a compatibility layer for DS graphics, audio, input, and cartridge
access. vitaGL drives rendering on the Vita GPU. The port reads game data from
your own cartridge dump at runtime.

## Install on PS Vita

This source tree is version 1.0.1. It accepts any SHA-1 hash for the EU
`BK9P` dump, and adds data mods, offline Avatar Tag cards, and a fix for the
mod loader lock that blocked the first read of a modded file.
See the [1.0.1 release notes](docs/releases/v1.0.1.md), the
[1.0.0 release notes](docs/releases/v1.0.0.md),
the [0.9.0 release notes](docs/releases/v0.9.0.md), the
[0.8.0 release notes](docs/releases/v0.8.0.md), and the
[0.7.0 release notes](docs/releases/v0.7.0.md).

1. On a homebrew-enabled PS Vita with VitaShell, set up the shader compiler
   (`libshacccg.suprx`). Follow the [vitaGL setup instructions](https://github.com/Rinnegatamante/vitaGL#prerequisites).
2. Copy `recoded_v<version>.vpk` to the Vita over USB or FTP. Open the file in
   VitaShell to install it. If you need a VPK, see [Build the VPK](#build-the-vpk).
3. Create `ux0:data/khrecoded/` and copy your own full European Nintendo DS ROM
   dump (256 MiB) into it as `coded.nds`. The cartridge code is `BK9P`. The port
   checks the file size and game code only. Any SHA-1 hash is accepted.
4. Launch **Kingdom Hearts RE:CODED - VITA REMIX** from the LiveArea bubble. Press
   **L + R + Select** to open the Port Menu.

With the default controls, use the left stick to move and the right stick to
turn the camera. Tap **R** to lock onto or release a target. Flick the right
stick left or right while locked on to switch targets. You can change
**Lock-on controls** and **Button icons** under **Gameplay** in the Port Menu.
Restart the game after changing the icon style.

## Frame rate

The game updates at 30 FPS. In **Video** > **3D frame rate**, select **60
(interpolated)** to draw smooth in-between 3D frames at 60 Hz. Game logic,
timers, and 2D screens stay at 30 FPS. This is frame interpolation, not a full
60 FPS game-logic port.

## Optional Steam cutscenes

Select **Re:coded** in the [Steam extractor](https://github.com/ggdrn/khdays-steam-extractor#extract-recoded)
using your own copy of *KINGDOM HEARTS HD 1.5+2.5 ReMIX*. Choose a subtitle
language and extract to `recoded_movie/`. Copy the folder into
`ux0:data/khrecoded/` and name it `movie` on the Vita, or merge its contents
into `ux0:data/khrecoded/movie/`. The MP4s, `scenes.txt`, and `theater.txt`
belong directly inside `movie`.

The story map covers all 15 native DS movie files and 67 events originally
rendered by the DS engine in the European version. The mapped clips play during
the story at the matching event. Press **Start** to skip an HD event once the
video has started. The game resumes through its own script skip routine.
The map splits Theater compilations around DS gameplay and preserves the
remaining DS dialogue or tutorials when an HD video covers part of an event.
Unmapped events and clips that fail to load use the original DS scene.

For the complete 74-clip catalog, open the Port Menu with **L + R + Select**
and use **L/R** to select **HD Theater**. Use **Up/Down** to browse, **Left/Right**
to change pages and **Cross** to play. During a clip, **Select** pauses or resumes
and **Start** or **Circle** returns to the catalog. The HD player uses the
embedded MP4 audio. Exporting only mapped scenes omits the full Theater catalog.

For custom subtitles, replace the timing file and PNG atlas in
`movie/subtitles/<language>/` and set `movie/subtitles/official-language.txt`
to that language code. Custom Brazilian Portuguese pairs can go under
`movie/subtitles/pt-br/` and take priority for their clips.

## Avatar Tag Mode

Install version 0.7.1 or later on both Vitas, connect them to the same local
Wi-Fi network, and start **Tag Mode** from **Avatar Menu**. Keep Tag Mode open
on both systems until the cards appear, then confirm in the game to keep them.
The network must allow traffic between consoles, including UDP broadcasts on
port 32770. Internet access and a PSN account are optional.

### Local Tag cards (one Vita, no Wi-Fi)

Open the Port Menu (**L + R + Select**), go to **Gameplay** > **Local Tag
cards**, and set it to **On (90 cards)**. Start **Tag Mode** from **Avatar
Menu** and confirm in the game. The port adds three local cards to the Tag
slots and fills the rest of the profile history with local cards on confirm,
for 90 received cards total. No Wi-Fi network or second Vita is needed. Each
Tag Mode session uses new card keys, so a later confirm can fill the history
again.

The Avatar Sector has 100 floors in the game's rules: one first floor, one for
each of the 90 received cards, and nine special floors. The game's profile
history holds at most 90 cards. Confirming with **Local Tag cards** on replaces
the old Tag history with the 90 local cards. The port calls the game's normal
history append routine and per-card confirm updates; it uses the normal save
and does not edit save files. This option is `avatar_local_tags = 1` in
`config.ini`. The 100-floor screen was not tested on a PS Vita in this
workspace.

## Mods

Data-file mods load at boot from `ux0:data/khrecoded/mods/`. Each folder is one
mod. Put an optional `mod.txt` with `name`, `version`, and `author` keys next
to a `rom/` folder. Paths under `rom/` mirror the game's NitroFS file system:

```
ux0:data/khrecoded/mods/MyMod/mod.txt
ux0:data/khrecoded/mods/MyMod/rom/mv/802.mods   -> /mv/802.mods
ux0:data/khrecoded/mods/MyMod/rom/ui/btl/btl_en.p2
```

Mods load in folder-name order; if two mods replace the same file, the last
folder wins. Folders that start with `_` or `.` are skipped, and files that
start with `.` are skipped. Turn mods off in **System** > **Mod support** or
with `mods = 0` in `config.ini`. Open **System** > **View mods** to see load
order, metadata, skipped files, and conflict warnings for overlapping files.
Restart the game after changing mods.

Limits: 32 mod folders, 192 replaced files, and 64 MiB per file. Overlay files
(`ov000`..`ov104`) are rejected because overlay code is linked into the VPK;
code mods are not supported. The loader patches the dump's FAT entries in
memory to point at virtual ROM ranges and serves the bytes from your mod files.
It never writes to `coded.nds`. The port's own preloaded tabs and title marker
follow the same overrides.

## Setup checks, crash reports, and save safety

At boot the port checks `ux0:data/khrecoded/coded.nds`, the data folder and its
write access, the shader compiler (`ur0:data/libshacccg.suprx` or
`ux0:data/libshacccg.suprx`), and `config.ini`. The ROM check needs a full
256 MiB `BK9P` dump. It does not check the SHA-1 hash. If a required item is missing,
the port shows a text screen with the fix and exits before video starts. If
`config.ini` has malformed or out-of-range lines, a warning screen says how many
lines were ignored and how to fix or delete the file, then continues with the
loaded settings. The movie folder is optional. Open **System** > **Setup check**
to see the current status.

If the game crashes, the fault handler shows the fault address, registers,
current overlay, and loaded overlays on a simple text screen. It waits 30
seconds or until you press a button. This screen needs the optional `kubridge`
kernel plugin; without it, the game still runs but crash reports are not
installed. Logs are in `ux0:data/khrecoded/logs/`.
Use **System** > **Export logs** to copy the previous and current logs into one
combined file there.

Saves are written through `coded.sav.tmp` and rotated with `coded.sav.old` so a
power loss during a save can be recovered on the next boot. Use **System** >
**Backup save** to copy `coded.sav` to `coded.sav.bak`, and **Restore save** to
copy it back after confirmation. Restart the game before saving after a
restore.

## Build the VPK

Install Python 3, Ninja, and VitaSDK with `VITASDK` set. The build links
vitaGL, vitaShaRK, SceShaccCgExt, mathneon, kubridge, and taiHEN.

From this repository, place your `coded.nds` one directory above it and run:

```sh
git clone https://github.com/kh-recoded-decomp/kh-recoded-decomp.git ../kh-recoded-decomp
python3 tools/setup_decomp.py
python3 tools/build_vpk.py --full --no-bump
```

The setup script prepares the decompilation revision pinned in `DECOMP_COMMIT`.
Find the VPK in `build/VPK/`. See the [native integration notes](docs/NATIVE_INTEGRATION.md)
and [third-party notices](THIRD_PARTY_NOTICES.md) for more detail.

Host checks for the settings, mod loader, and local Tag cards need no VitaSDK:

```sh
sh tools/config_test/run.sh
sh tools/mod_test/run.sh
sh tools/avatar_test/run.sh
sh tools/avatar_lan_test/run.sh
sh tools/romfs_test/run.sh
```

See [docs/BOUNTY_TERMS.md](docs/BOUNTY_TERMS.md) for the feature-to-term map and
the current verification limits.

## Credits

- **galetote** — PS Vita port.
- [@Rinnegatamante](https://github.com/Rinnegatamante) — vitaGL.
- [@vitasdk](https://github.com/vitasdk) and contributors — VitaSDK.
- [@Yokimitsuro](https://github.com/Yokimitsuro) and
  [@ricky074game](https://github.com/ricky074game) — Re:coded decompilation.

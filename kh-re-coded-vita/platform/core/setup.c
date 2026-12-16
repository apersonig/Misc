#include "setup.h"

#include "config.h"
#include "hd_movie.h"
#include "log.h"
#include "paths.h"
#include "rom.h"
#include "save_file.h"
#include "textscreen.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <stdio.h>
#include <string.h>

enum {
    PROBE_MISSING = 0,
    PROBE_SIZE,
    PROBE_GAME,
    PROBE_FILE_OK,
};

static int s_data_ok;
static int s_shader_ok;
static char s_shader_path[64];
static int s_rom_probe;
static int s_rom_verified;
static int s_movie_dir;
static int s_config_existed;
static int s_config_bad;

static int is_dir(const char *path)
{
    SceIoStat st;
    return sceIoGetstat(path, &st) >= 0 && SCE_S_ISDIR(st.st_mode);
}

static int is_file(const char *path)
{
    SceIoStat st;
    return sceIoGetstat(path, &st) >= 0 && SCE_S_ISREG(st.st_mode);
}

static int dir_writable(const char *path)
{
    char probe[128];
    if (snprintf(probe, sizeof(probe), "%s/.kh_setup_probe", path) >= (int)sizeof(probe))
        return 0;
    const SceUID fd = sceIoOpen(probe, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd < 0)
        return 0;
    sceIoClose(fd);
    sceIoRemove(probe);
    return 1;
}

static int probe_rom(const char *path)
{
    SceIoStat st;
    if (sceIoGetstat(path, &st) < 0 || !SCE_S_ISREG(st.st_mode))
        return PROBE_MISSING;
    if ((uint64_t)st.st_size != ROM_EXPECTED_SIZE)
        return PROBE_SIZE;
    const SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0)
        return PROBE_MISSING;
    uint8_t header[0x200];
    const int got = sceIoRead(fd, header, sizeof(header));
    sceIoClose(fd);
    if (got < 0x10 || memcmp(header + 0x0c, ROM_GAMECODE, 4) != 0)
        return PROBE_GAME;
    return PROBE_FILE_OK;
}

void kh_setup_boot(int config_existed)
{
    s_data_ok = is_dir(KH_DATA_DIR) && dir_writable(KH_DATA_DIR);
    s_config_existed = config_existed;
    s_config_bad = kh_config_bad_lines;
    s_movie_dir = is_dir(KH_MOVIE_DIR);

    s_shader_path[0] = 0;
    s_shader_ok = 0;
    if (is_file("ur0:data/libshacccg.suprx")) {
        s_shader_ok = 1;
        snprintf(s_shader_path, sizeof(s_shader_path), "ur0:data/libshacccg.suprx");
    } else if (is_file("ux0:data/libshacccg.suprx")) {
        s_shader_ok = 1;
        snprintf(s_shader_path, sizeof(s_shader_path), "ux0:data/libshacccg.suprx");
    }

    s_rom_probe = probe_rom(KH_ROM_PATH);
    s_rom_verified = 0;
    LOG("setup: data folder %s, ROM %s, shader %s, config %s, movie folder %s",
        s_data_ok ? "OK" : "MISSING",
        s_rom_probe == PROBE_FILE_OK ? "file OK (hash checked after video init)" :
        s_rom_probe == PROBE_MISSING ? "missing" :
        s_rom_probe == PROBE_SIZE ? "wrong size" : "wrong game code",
        s_shader_ok ? s_shader_path : "MISSING (ur0:data/libshacccg.suprx)",
        !s_config_existed ? "created with defaults" : s_config_bad ? "has invalid settings" : "OK",
        s_movie_dir ? "found" : "not found (optional)");
    if (s_config_bad)
        LOG("setup: config has %d invalid line%s; fix or delete %s to reset",
            s_config_bad, s_config_bad == 1 ? "" : "s", KH_CONFIG_PATH);
}

int kh_setup_has_errors(void)
{
    return !s_data_ok || s_rom_probe != PROBE_FILE_OK || !s_shader_ok;
}

int kh_setup_has_warnings(void)
{
    return s_config_bad > 0;
}

void kh_setup_show_warnings(void)
{
    const uint32_t bg = 0xff101010u, white = 0xffffffffu, dim = 0xffb0b0b0u;
    char line[64];
    int row = 0;
    kh_textscreen_clear(bg);
    kh_textscreen_text(0, row++, "KINGDOM HEARTS RE:CODED - CONFIG WARNING", white);
    row++;
    snprintf(line, sizeof(line), "config.ini has %d invalid line%s. Defaults were used.",
             s_config_bad, s_config_bad == 1 ? "" : "s");
    kh_textscreen_text(0, row++, line, white);
    kh_textscreen_text(0, row++, "Edit or delete ux0:data/khrecoded/config.ini, then restart.", dim);
    kh_textscreen_text(0, row++, "The game will continue with the settings that loaded.", dim);
    row = KH_TEXT_SCREEN_ROWS - 2;
    kh_textscreen_text(0, row++, "Press Cross, Circle or Start to continue (or wait 15 s).", white);
    kh_textscreen_present();
    kh_textscreen_wait(15000);
}

void kh_setup_show_errors(void)
{
    const uint32_t bg = 0xff101010u, white = 0xffffffffu, dim = 0xffb0b0b0u;
    int row = 0;

    kh_textscreen_clear(bg);
    kh_textscreen_text(0, row++, "KINGDOM HEARTS RE:CODED - SETUP CHECK", white);
    kh_textscreen_text(0, row++, "The port cannot start until these problems are fixed:", dim);
    row++;

    if (!s_data_ok) {
        kh_textscreen_text(0, row++, "MEMORY CARD FOLDER", white);
        kh_textscreen_text(0, row++, "  Cannot create ux0:data/khrecoded.", dim);
        kh_textscreen_text(0, row++, "  Check the memory card and free space, then restart.", dim);
        row++;
    }
    if (s_rom_probe != PROBE_FILE_OK) {
        kh_textscreen_text(0, row++, "ROM FILE", white);
        if (s_rom_probe == PROBE_MISSING) {
            kh_textscreen_text(0, row++, "  Missing: ux0:data/khrecoded/coded.nds", dim);
            kh_textscreen_text(0, row++, "  Copy your own European Re:coded (BK9P) dump there.", dim);
        } else if (s_rom_probe == PROBE_SIZE) {
            kh_textscreen_text(0, row++, "  Wrong size: ux0:data/khrecoded/coded.nds", dim);
            kh_textscreen_text(0, row++, "  Re-copy the full 256 MiB European cartridge dump.", dim);
        } else {
            kh_textscreen_text(0, row++, "  Not a European Re:coded (BK9P) dump.", dim);
            kh_textscreen_text(0, row++, "  Replace ux0:data/khrecoded/coded.nds with the EU dump.", dim);
        }
        row++;
    }
    if (!s_shader_ok) {
        kh_textscreen_text(0, row++, "SHADER COMPILER", white);
        kh_textscreen_text(0, row++, "  Missing: libshacccg.suprx", dim);
        kh_textscreen_text(0, row++, "  Copy it to ur0:data/libshacccg.suprx", dim);
        kh_textscreen_text(0, row++, "  (or ux0:data/libshacccg.suprx). See the vitaGL guide.", dim);
        row++;
    }
    row = KH_TEXT_SCREEN_ROWS - 3;
    kh_textscreen_text(0, row++, "Details are in ux0:data/khrecoded/log.txt", dim);
    kh_textscreen_text(0, row++, "Press Cross, Circle or Start to exit.", white);
    kh_textscreen_present();
    kh_textscreen_wait(0);
}

void kh_setup_set_rom_ok(void)
{
    s_rom_probe = PROBE_FILE_OK;
    s_rom_verified = 1;
}

int kh_setup_lines(char lines[][KH_SETUP_LINE], int max_lines)
{
    int n = 0;
#define LINE(...) do { if (n < max_lines) snprintf(lines[n++], KH_SETUP_LINE, __VA_ARGS__); } while (0)
    if (!s_data_ok)
        LINE("Folder ux0:data/khrecoded: MISSING or not writable");
    if (s_rom_probe != PROBE_FILE_OK)
        LINE("ROM: %s", s_rom_probe == PROBE_MISSING ? "MISSING (coded.nds not found)" :
             s_rom_probe == PROBE_SIZE ? "WRONG SIZE (expected 256 MiB)" : "WRONG GAME (need EU BK9P)");
    else if (s_rom_verified)
        LINE("ROM: OK (EU BK9P, SHA-1 accepted)");
    else
        LINE("ROM: file OK (SHA-1 not checked yet)");
    LINE("Shader compiler: %s", s_shader_ok ? "OK" : "MISSING (ur0:data/libshacccg.suprx)");
    if (s_shader_ok)
        LINE("  %.58s", s_shader_path);
    LINE("HD cutscenes: %s", s_movie_dir ? "movie folder found" : "not found (optional)");
    if (!s_config_existed)
        LINE("Config: created with defaults");
    else if (s_config_bad)
        LINE("Config: %d invalid line%s ignored (fix config.ini)", s_config_bad,
             s_config_bad == 1 ? "" : "s");
    else
        LINE("Config: OK");
    LINE("Save file: %s", kh_save_file_exists() ? "found" : "none yet");
    LINE("Save backup: %s", kh_save_backup_exists() ? "found" : "none yet");
    LINE("Log: ux0:data/khrecoded/log.txt");
#undef LINE
    return n;
}

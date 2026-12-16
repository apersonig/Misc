#include "mod.h"

#include "config.h"
#include "log.h"
#include "paths.h"
#include "rom.h"
#include "nitro/romfs.h"

#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KH_MODS_DIR KH_DATA_DIR "/mods"
#define MOD_MAX 32
#define MOD_FILES_MAX 192
#define MOD_PATH_MAX 384
/* Virtual ranges stay below 0x80000000: FSi_ROMFAT_SeekFile uses signed 32-bit offsets. */
#define MOD_VA_BASE 0x20000000u
#define MOD_VA_LIMIT 0x78000000u
#define MOD_FILE_MAX (64u * 1024u * 1024u)
#define MOD_ROM_DEPTH 8
#define MOD_FD_CACHE 8

typedef struct {
    char name[64];
    char folder[48];
    char version[24];
    char author[48];
    int files;
    int rejected;
} ModEntry;

typedef struct {
    uint32_t va, size;
    uint32_t fat_offset;
    uint32_t providers; /* bit mask of mods that supplied this file */
    int mod_index;      /* winning mod */
    char vpath[MOD_PATH_MAX];
    char rom_path[MOD_PATH_MAX];
} ModFile;

typedef struct {
    int file;
    SceUID fd;
    uint32_t age;
} ModFdSlot;

static ModEntry s_mods[MOD_MAX];
static int s_mod_count;
static ModFile s_files[MOD_FILES_MAX];
static int s_file_count;
static uint32_t s_next_va = MOD_VA_BASE, s_min_va = 0xffffffffu, s_max_va;
static ModFdSlot s_fds[MOD_FD_CACHE];
static uint32_t s_fd_tick;
static SceUID s_mutex = -1;

static const char s_readme[] =
    "Re:coded Vita mods\n"
    "\n"
    "Put each mod in its own folder here. Example:\n"
    "  mods/MyMod/mod.txt          optional: name, version, author\n"
    "  mods/MyMod/rom/mv/802.mods  replaces the ROM file /mv/802.mods\n"
    "\n"
    "Files under rom/ mirror paths in the game's NitroFS file system.\n"
    "Folders starting with '_' or '.' are ignored.\n"
    "Mods load in folder-name order; the last mod with a file wins.\n"
    "Overlay files (ov000..ov104) cannot be replaced: game code is native.\n"
    "Up to 192 files and 32 mod folders are supported.\n";

static void lock(void)
{
    if (s_mutex >= 0)
        sceKernelLockMutex(s_mutex, 1, NULL);
}

static void unlock(void)
{
    if (s_mutex >= 0)
        sceKernelUnlockMutex(s_mutex, 1);
}

static void fd_forget(int file)
{
    for (int i = 0; i < MOD_FD_CACHE; i++) {
        if (s_fds[i].fd >= 0 && s_fds[i].file == file) {
            sceIoClose(s_fds[i].fd);
            s_fds[i].fd = -1;
            s_fds[i].file = -1;
        }
    }
}

static SceUID fd_open(int file)
{
    for (int i = 0; i < MOD_FD_CACHE; i++) {
        if (s_fds[i].fd >= 0 && s_fds[i].file == file) {
            s_fds[i].age = ++s_fd_tick;
            return s_fds[i].fd;
        }
    }
    int slot = -1;
    for (int i = 0; i < MOD_FD_CACHE; i++) {
        if (s_fds[i].fd < 0) {
            slot = i;
            break;
        }
        if (slot < 0 || s_fds[i].age < s_fds[slot].age)
            slot = i;
    }
    if (s_fds[slot].fd >= 0) {
        sceIoClose(s_fds[slot].fd);
        s_fds[slot].fd = -1;
    }
    const SceUID fd = sceIoOpen(s_files[file].vpath, SCE_O_RDONLY, 0);
    if (fd < 0)
        return fd;
    s_fds[slot].file = file;
    s_fds[slot].fd = fd;
    s_fds[slot].age = ++s_fd_tick;
    return fd;
}

static void reset_state(void)
{
    for (int i = 0; i < MOD_FD_CACHE; i++) {
        if (s_fds[i].fd >= 0)
            sceIoClose(s_fds[i].fd);
        s_fds[i].file = -1;
        s_fds[i].fd = -1;
        s_fds[i].age = 0;
    }
    memset(s_mods, 0, sizeof(s_mods));
    memset(s_files, 0, sizeof(s_files));
    s_mod_count = 0;
    s_file_count = 0;
    s_next_va = MOD_VA_BASE;
    s_min_va = 0xffffffffu;
    s_max_va = 0;
    s_fd_tick = 0;
}

static char *trim(char *text)
{
    char *end;
    while (*text == ' ' || *text == '\t' || *text == '\r')
        text++;
    end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' ||
                          end[-1] == '\n'))
        end--;
    *end = 0;
    return text;
}

static void copy_field(char *dst, size_t size, const char *src)
{
    if (!size)
        return;
    size_t i = 0;
    for (; i + 1 < size && src[i]; i++)
        dst[i] = src[i];
    dst[i] = 0;
}

static int path_join(char *dst, size_t capacity, const char *left, const char *right)
{
    const size_t l = strlen(left), r = strlen(right);
    if (l + 1 + r + 1 > capacity)
        return 0;
    memcpy(dst, left, l);
    dst[l] = '/';
    memcpy(dst + l + 1, right, r + 1);
    return 1;
}

static void read_mod_txt(const char *folder_path, ModEntry *mod)
{
    char path[MOD_PATH_MAX], buf[1024];
    if (!path_join(path, sizeof(path), folder_path, "mod.txt"))
        return;
    const SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0)
        return;
    const int got = sceIoRead(fd, buf, sizeof(buf) - 1);
    sceIoClose(fd);
    if (got <= 0)
        return;
    buf[got] = 0;
    char *line = buf;
    while (*line) {
        char *next = strchr(line, '\n');
        if (next)
            *next++ = 0;
        char *eq = strchr(line, '=');
        if (eq) {
            *eq = 0;
            char *key = trim(line), *value = trim(eq + 1);
            if (!strcmp(key, "name"))
                copy_field(mod->name, sizeof(mod->name), value);
            else if (!strcmp(key, "version"))
                copy_field(mod->version, sizeof(mod->version), value);
            else if (!strcmp(key, "author"))
                copy_field(mod->author, sizeof(mod->author), value);
        }
        if (!next)
            break;
        line = next;
    }
}

static uint32_t alloc_va(uint32_t size)
{
    if (s_next_va >= MOD_VA_LIMIT || size > MOD_VA_LIMIT - s_next_va)
        return 0;
    const uint32_t va = s_next_va;
    uint64_t next = (uint64_t)va + size;
    next = (next + 0xfffu) & ~(uint64_t)0xfffu;
    s_next_va = next > MOD_VA_LIMIT ? MOD_VA_LIMIT : (uint32_t)next;
    return va;
}

static int find_fat_entry(uint32_t fat_offset)
{
    for (int i = 0; i < s_file_count; i++)
        if (s_files[i].fat_offset == fat_offset)
            return i;
    return -1;
}

static void add_file(const char *mod_name, const char *vpath, const char *rom_path,
                     uint64_t size, int mod_index)
{
    KhRomFile rf;
    if (!size || size > MOD_FILE_MAX) {
        LOG("mods: %s: skipped %s (size %llu, limit %u)", mod_name, rom_path,
            (unsigned long long)size, MOD_FILE_MAX);
        s_mods[mod_index].rejected++;
        return;
    }
    int found = kh_romfs_lookup_original(rom_path, &rf);
    if (!found && rom_path[0] == '/' && !strchr(rom_path + 1, '/')) {
        /* Overlay names in s_names have no leading slash ("ov015"). */
        found = kh_romfs_lookup_original(rom_path + 1, &rf);
    }
    if (!found) {
        LOGV("mods: %s: no ROM file %s", mod_name, rom_path);
        s_mods[mod_index].rejected++;
        return;
    }
    if (rf.overlay) {
        LOG("mods: %s: %s is an overlay file; overlay code cannot be replaced",
            mod_name, rom_path);
        s_mods[mod_index].rejected++;
        return;
    }
    const int existing = find_fat_entry(rf.fat_offset);
    if (existing < 0 && s_file_count >= MOD_FILES_MAX) {
        LOG("mods: %s: skipped %s (file limit %d reached)", mod_name, rom_path,
            MOD_FILES_MAX);
        s_mods[mod_index].rejected++;
        return;
    }
    const uint32_t va = alloc_va((uint32_t)size);
    if (!va) {
        LOG("mods: %s: skipped %s (virtual address space full)", mod_name, rom_path);
        s_mods[mod_index].rejected++;
        return;
    }
    const uint32_t fat[2] = { va, va + (uint32_t)size };
    if (rom_patch(rf.fat_offset, fat, sizeof(fat)) < 0) {
        LOG("mods: %s: skipped %s (cannot patch FAT)", mod_name, rom_path);
        s_mods[mod_index].rejected++;
        return;
    }
    kh_romfs_set_override(rf.id, va, (uint32_t)size);
    int idx = existing;
    if (idx < 0) {
        idx = s_file_count++;
    } else {
        const int previous = s_files[idx].mod_index;
        fd_forget(idx);
        LOG("mods: %s: %s replaces an earlier mod file (%u -> %u bytes)", mod_name,
            rom_path, s_files[idx].size, (uint32_t)size);
        if (previous != mod_index)
            LOG("mods: warning: %s comes from '%s' and '%s'; '%s' wins (later in load order)",
                rom_path, s_mods[previous].name, s_mods[mod_index].name, mod_name);
    }
    ModFile *file = &s_files[idx];
    file->va = va;
    file->size = (uint32_t)size;
    file->fat_offset = rf.fat_offset;
    if (existing < 0)
        file->providers = 1u << mod_index;
    else
        file->providers |= 1u << mod_index;
    file->mod_index = mod_index;
    copy_field(file->vpath, sizeof(file->vpath), vpath);
    copy_field(file->rom_path, sizeof(file->rom_path), rom_path);
    if (va < s_min_va)
        s_min_va = va;
    if (va + (uint32_t)size > s_max_va)
        s_max_va = va + (uint32_t)size;
    s_mods[mod_index].files++;
    LOG("mods: %s: %s -> %u bytes at %08x (ROM file was %u)", mod_name, rom_path,
        (uint32_t)size, (unsigned)va, rf.size);
}

static void scan_rom_dir(const char *mod_name, const char *fs_dir, const char *rel_dir,
                         int mod_index, int depth)
{
    if (depth > MOD_ROM_DEPTH)
        return;
    const SceUID dir = sceIoDopen(fs_dir);
    if (dir < 0)
        return;
    SceIoDirent entry;
    while (sceIoDread(dir, &entry) > 0) {
        const char *name = entry.d_name;
        if (!name[0] || name[0] == '.')
            continue;
        char vpath[MOD_PATH_MAX], rom_path[MOD_PATH_MAX];
        if (!path_join(vpath, sizeof(vpath), fs_dir, name))
            continue;
        if (rel_dir[0]) {
            if (!path_join(rom_path, sizeof(rom_path), rel_dir, name))
                continue;
        } else {
            const size_t n = strlen(name);
            if (n + 2 > sizeof(rom_path))
                continue;
            rom_path[0] = '/';
            memcpy(rom_path + 1, name, n + 1);
        }
        if (SCE_S_ISDIR(entry.d_stat.st_mode)) {
            scan_rom_dir(mod_name, vpath, rom_path, mod_index, depth + 1);
        } else if (SCE_S_ISREG(entry.d_stat.st_mode)) {
            const int64_t size = entry.d_stat.st_size;
            if (size > 0)
                add_file(mod_name, vpath, rom_path, (uint64_t)size, mod_index);
        }
    }
    sceIoDclose(dir);
}

static int name_cmp(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

void kh_mod_init(void)
{
    reset_state();
    if (!kh_config.mods) {
        LOG("mods: disabled (mods = 0)");
        return;
    }
    if (s_mutex < 0)
        s_mutex = sceKernelCreateMutex("kh_mod_fd", 0, 0, NULL);

    sceIoMkdir(KH_MODS_DIR, 0777);
    const SceUID readme = sceIoOpen(KH_MODS_DIR "/README.txt",
                                    SCE_O_WRONLY | SCE_O_CREAT | SCE_O_EXCL, 0777);
    if (readme >= 0) {
        sceIoWrite(readme, s_readme, (unsigned)strlen(s_readme));
        sceIoClose(readme);
    }

    char folders[MOD_MAX][48];
    int folder_count = 0;
    const SceUID root = sceIoDopen(KH_MODS_DIR);
    if (root < 0) {
        LOG("mods: cannot open " KH_MODS_DIR " (%08x)", (unsigned)root);
        return;
    }
    SceIoDirent entry;
    while (sceIoDread(root, &entry) > 0) {
        const char *name = entry.d_name;
        if (!name[0] || name[0] == '.' || name[0] == '_' ||
            !SCE_S_ISDIR(entry.d_stat.st_mode))
            continue;
        if (strlen(name) >= sizeof(folders[0])) {
            LOG("mods: skipped folder with a name that is too long");
            continue;
        }
        if (folder_count >= MOD_MAX) {
            LOG("mods: too many mod folders (limit %d)", MOD_MAX);
            break;
        }
        copy_field(folders[folder_count++], sizeof(folders[0]), name);
    }
    sceIoDclose(root);
    qsort(folders, (size_t)folder_count, sizeof(folders[0]), name_cmp);

    for (int i = 0; i < folder_count; i++) {
        const char *folder = folders[i];
        char base[MOD_PATH_MAX], rom_dir[MOD_PATH_MAX];
        if (!path_join(base, sizeof(base), KH_MODS_DIR, folder) ||
            !path_join(rom_dir, sizeof(rom_dir), base, "rom"))
            continue;
        SceIoStat st;
        if (sceIoGetstat(rom_dir, &st) < 0 || !SCE_S_ISDIR(st.st_mode)) {
            LOGV("mods: %s: no rom/ folder", folder);
            continue;
        }
        if (s_mod_count >= MOD_MAX)
            break;
        ModEntry *mod = &s_mods[s_mod_count];
        copy_field(mod->folder, sizeof(mod->folder), folder);
        copy_field(mod->name, sizeof(mod->name), folder);
        read_mod_txt(base, mod);
        scan_rom_dir(mod->name, rom_dir, "", s_mod_count, 0);
        if (mod->files > 0 || mod->rejected > 0) {
            LOG("mods: loaded '%s' (%d file%s)%s%s%s%s", mod->name, mod->files,
                mod->files == 1 ? "" : "s",
                mod->version[0] ? ", version " : "", mod->version,
                mod->author[0] ? ", by " : "", mod->author);
            if (mod->rejected > 0)
                LOG("mods: '%s': %d file%s skipped (see warnings above)", mod->name,
                    mod->rejected, mod->rejected == 1 ? "" : "s");
            s_mod_count++;
        }
    }
    LOG("mods: %d mod%s active, %u file override%s", s_mod_count,
        s_mod_count == 1 ? "" : "s", (unsigned)s_file_count,
        s_file_count == 1 ? "" : "s");
}

int kh_mod_read(uint32_t offset, void *dst, uint32_t size)
{
    if (!s_file_count || offset < s_min_va || offset >= s_max_va)
        return -1;
    lock();
    int idx = -1;
    for (int i = 0; i < s_file_count; i++) {
        const uint32_t lo = s_files[i].va, hi = lo + s_files[i].size;
        if (offset >= lo && offset < hi) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        unlock();
        return -1;
    }
    const ModFile *file = &s_files[idx];
    const uint32_t avail = file->va + file->size - offset;
    const uint32_t n = size < avail ? size : avail;
    if (!dst || !n) {
        unlock();
        return 0;
    }
    const SceUID fd = fd_open(idx);
    if (fd < 0) {
        unlock();
        return 0;
    }
    const int got = sceIoPread(fd, dst, n, (int64_t)(offset - file->va));
    unlock();
    return got < 0 ? 0 : got;
}

static int popcount32(uint32_t v)
{
    int n = 0;
    while (v) {
        v &= v - 1;
        n++;
    }
    return n;
}

int kh_mod_count(void)
{
    return s_mod_count;
}

int kh_mod_get_info(int index, KhModInfo *out)
{
    if (!out || index < 0 || index >= s_mod_count)
        return 0;
    const ModEntry *mod = &s_mods[index];
    memset(out, 0, sizeof(*out));
    copy_field(out->name, sizeof(out->name), mod->name);
    copy_field(out->folder, sizeof(out->folder), mod->folder);
    copy_field(out->version, sizeof(out->version), mod->version);
    copy_field(out->author, sizeof(out->author), mod->author);
    out->files = mod->files;
    out->rejected = mod->rejected;
    for (int i = 0; i < s_file_count; i++)
        if (popcount32(s_files[i].providers) > 1 && (s_files[i].providers & (1u << index)))
            out->conflicts++;
    return 1;
}

int kh_mod_conflict_count(void)
{
    int n = 0;
    for (int i = 0; i < s_file_count; i++)
        if (popcount32(s_files[i].providers) > 1)
            n++;
    return n;
}

int kh_mod_get_conflict(int index, KhModConflictInfo *out)
{
    int seen = 0;
    if (!out || index < 0)
        return 0;
    for (int i = 0; i < s_file_count; i++) {
        const ModFile *file = &s_files[i];
        if (popcount32(file->providers) <= 1)
            continue;
        if (seen++ != index)
            continue;
        memset(out, 0, sizeof(*out));
        copy_field(out->rom_path, sizeof(out->rom_path), file->rom_path);
        copy_field(out->winner, sizeof(out->winner),
                   file->mod_index >= 0 && file->mod_index < s_mod_count ?
                   s_mods[file->mod_index].name : "?");
        out->providers = popcount32(file->providers);
        size_t used = 0;
        for (int m = 0; m < s_mod_count; m++) {
            if (m == file->mod_index || !(file->providers & (1u << m)))
                continue;
            const int wrote = snprintf(out->others + used, sizeof(out->others) - used,
                                      "%s%s", used ? ", " : "", s_mods[m].name);
            if (wrote <= 0 || (size_t)wrote >= sizeof(out->others) - used)
                break;
            used += (size_t)wrote;
        }
        return 1;
    }
    return 0;
}


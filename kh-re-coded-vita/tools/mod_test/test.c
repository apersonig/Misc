#include "mod.h"
#include "config.h"
#include "rom.h"
#include "nitro/romfs.h"

#include <assert.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

KhConfig kh_config;
int kh_log_verbose = 1;

static char s_log[8192];

int log_printf(const char *fmt, ...)
{
    const size_t used = strlen(s_log);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_log + used, sizeof(s_log) - used, fmt, ap);
    va_end(ap);
    return 0;
}

/* ---- in-memory VFS ----------------------------------------------------------------------- */

typedef struct {
    const char *path;
    int dir;
    const char *data;
    unsigned size;
} Node;

static Node s_nodes[80];
static int s_node_count;

static void add_node(const char *path, int dir, const char *data)
{
    assert(s_node_count < (int)(sizeof(s_nodes) / sizeof(s_nodes[0])));
    s_nodes[s_node_count].path = path;
    s_nodes[s_node_count].dir = dir;
    s_nodes[s_node_count].data = data;
    s_nodes[s_node_count].size = data ? (unsigned)strlen(data) : 0;
    s_node_count++;
}

typedef struct {
    int used;
    int is_dir;
    int node;
    unsigned pos;
    int cursor;
} Handle;

static Handle s_handles[64];

static int node_find(const char *path)
{
    for (int i = 0; i < s_node_count; i++)
        if (!strcmp(s_nodes[i].path, path))
            return i;
    return -1;
}

static SceUID handle_alloc(void)
{
    for (int i = 0; i < (int)(sizeof(s_handles) / sizeof(s_handles[0])); i++) {
        if (!s_handles[i].used) {
            memset(&s_handles[i], 0, sizeof(s_handles[i]));
            s_handles[i].used = 1;
            return 10 + i;
        }
    }
    return -1;
}

static Handle *handle_get(SceUID fd)
{
    const int i = fd - 10;
    if (i < 0 || i >= (int)(sizeof(s_handles) / sizeof(s_handles[0])) || !s_handles[i].used)
        return NULL;
    return &s_handles[i];
}

SceUID sceIoOpen(const char *path, int flags, int mode)
{
    (void)mode;
    const int i = node_find(path);
    if (i < 0 || s_nodes[i].dir)
        return -1;
    if (flags & SCE_O_WRONLY)
        return -1; /* includes the optional README creation */
    const SceUID fd = handle_alloc();
    if (fd < 0)
        return -1;
    Handle *h = handle_get(fd);
    h->node = i;
    return fd;
}

int sceIoClose(SceUID fd)
{
    Handle *h = handle_get(fd);
    if (!h)
        return -1;
    h->used = 0;
    return 0;
}

int sceIoRead(SceUID fd, void *data, unsigned int size)
{
    Handle *h = handle_get(fd);
    if (!h || h->is_dir)
        return -1;
    const Node *n = &s_nodes[h->node];
    if (h->pos >= n->size)
        return 0;
    unsigned take = n->size - h->pos;
    if (take > size)
        take = size;
    memcpy(data, n->data + h->pos, take);
    h->pos += take;
    return (int)take;
}

int sceIoPread(SceUID fd, void *data, unsigned int size, int64_t offset)
{
    Handle *h = handle_get(fd);
    if (!h || h->is_dir || offset < 0)
        return -1;
    const Node *n = &s_nodes[h->node];
    if ((uint64_t)offset >= n->size)
        return 0;
    unsigned take = n->size - (unsigned)offset;
    if (take > size)
        take = size;
    memcpy(data, n->data + offset, take);
    return (int)take;
}

int sceIoWrite(SceUID fd, const void *data, unsigned int size)
{
    (void)fd;
    (void)data;
    (void)size;
    return -1;
}

SceUID sceIoDopen(const char *dirname)
{
    const int i = node_find(dirname);
    if (i < 0 || !s_nodes[i].dir)
        return -1;
    const SceUID fd = handle_alloc();
    if (fd < 0)
        return -1;
    Handle *h = handle_get(fd);
    h->is_dir = 1;
    h->node = i;
    return fd;
}

int sceIoDread(SceUID fd, SceIoDirent *out)
{
    Handle *h = handle_get(fd);
    if (!h || !h->is_dir)
        return -1;
    const char *dir = s_nodes[h->node].path;
    const size_t dir_len = strlen(dir);
    while (h->cursor < s_node_count) {
        const Node *n = &s_nodes[h->cursor++];
        if (strncmp(n->path, dir, dir_len) || n->path[dir_len] != '/')
            continue;
        const char *name = n->path + dir_len + 1;
        if (!*name || strchr(name, '/') || strlen(name) >= sizeof(out->d_name))
            continue;
        memset(out, 0, sizeof(*out));
        strcpy(out->d_name, name);
        out->d_stat.st_mode = n->dir ? SCE_S_IFDIR : SCE_S_IFREG;
        out->d_stat.st_size = n->dir ? 0 : (int64_t)n->size;
        return 1;
    }
    return 0;
}

int sceIoDclose(SceUID fd)
{
    return sceIoClose(fd);
}

int sceIoGetstat(const char *path, SceIoStat *stat)
{
    const int i = node_find(path);
    if (i < 0)
        return -1;
    stat->st_mode = s_nodes[i].dir ? SCE_S_IFDIR : SCE_S_IFREG;
    stat->st_size = s_nodes[i].dir ? 0 : (int64_t)s_nodes[i].size;
    return 0;
}

int sceIoMkdir(const char *path, int mode)
{
    (void)mode;
    if (node_find(path) >= 0)
        return -1;
    add_node(path, 1, NULL);
    return 0;
}

SceUID sceKernelCreateMutex(const char *name, unsigned int attr, int initial_count, void *option)
{
    (void)name;
    (void)attr;
    (void)initial_count;
    (void)option;
    return 1;
}

int sceKernelLockMutex(SceUID mutex, int count, unsigned int *timeout)
{
    (void)mutex;
    (void)count;
    (void)timeout;
    return 0;
}

int sceKernelUnlockMutex(SceUID mutex, int count)
{
    (void)mutex;
    (void)count;
    return 0;
}

/* ---- ROM file table and FAT patches ------------------------------------------------------ */

static const struct {
    const char *path;
    uint32_t id, offset, size;
    int overlay;
} s_rom[] = {
    { "/mv/802.mods", 5, 0x1000, 100, 0 },
    { "/ui/btl/btl_en.p2", 7, 0x2000, 512, 0 },
    { "/data/test.bin", 9, 0x3000, 50, 0 },
    { "/ttl/ttl.p2", 8, 0x4000, 256, 0 },
    { "ov015", 20, 0x5000, 1000, 1 },
};

int kh_romfs_lookup_original(const char *path, KhRomFile *out)
{
    for (unsigned i = 0; i < sizeof(s_rom) / sizeof(s_rom[0]); i++) {
        if (strcmp(s_rom[i].path, path))
            continue;
        out->id = s_rom[i].id;
        out->offset = s_rom[i].offset;
        out->size = s_rom[i].size;
        out->fat_offset = 0x200 + s_rom[i].id * 8;
        out->overlay = s_rom[i].overlay;
        return 1;
    }
    return 0;
}

int kh_romfs_lookup(const char *path, KhRomFile *out)
{
    return kh_romfs_lookup_original(path, out);
}

typedef struct { uint32_t id, offset, size; } RomOverride;
static RomOverride s_overrides[16];
static int s_override_count;

void kh_romfs_set_override(uint32_t id, uint32_t offset, uint32_t size)
{
    assert(s_override_count < (int)(sizeof(s_overrides) / sizeof(s_overrides[0])));
    s_overrides[s_override_count].id = id;
    s_overrides[s_override_count].offset = offset;
    s_overrides[s_override_count].size = size;
    s_override_count++;
}

typedef struct {
    uint32_t offset, size;
    uint8_t data[16];
} Patch;

static Patch s_patches[32];
static int s_patch_count;

int rom_patch(uint32_t offset, const void *data, uint32_t size)
{
    assert(s_patch_count < (int)(sizeof(s_patches) / sizeof(s_patches[0])));
    assert(size <= sizeof(s_patches[0].data));
    s_patches[s_patch_count].offset = offset;
    s_patches[s_patch_count].size = size;
    memcpy(s_patches[s_patch_count].data, data, size);
    return s_patch_count++;
}

static int last_patch(uint32_t offset)
{
    int found = -1;
    for (int i = 0; i < s_patch_count; i++)
        if (s_patches[i].offset == offset)
            found = i;
    return found;
}

static uint32_t patch_u32(int id, unsigned word)
{
    const uint8_t *p = s_patches[id].data + word * 4;
    assert(s_patches[id].size >= (word + 1) * 4);
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void setup_tree(void)
{
    add_node("ux0:data/khrecoded/mods", 1, NULL);
    add_node("ux0:data/khrecoded/mods/README.txt", 0, "existing readme");
    add_node("ux0:data/khrecoded/mods/zeta", 1, NULL);
    add_node("ux0:data/khrecoded/mods/zeta/rom", 1, NULL);
    add_node("ux0:data/khrecoded/mods/zeta/rom/mv", 1, NULL);
    add_node("ux0:data/khrecoded/mods/zeta/rom/mv/802.mods", 0, "ZETA802");
    add_node("ux0:data/khrecoded/mods/alpha", 1, NULL);
    add_node("ux0:data/khrecoded/mods/alpha/mod.txt", 0,
             "name = Alpha Test\r\nversion = 1.2\nauthor = Tester\n");
    add_node("ux0:data/khrecoded/mods/alpha/rom", 1, NULL);
    add_node("ux0:data/khrecoded/mods/alpha/rom/ov015", 0, "OVERLAY");
    add_node("ux0:data/khrecoded/mods/alpha/rom/mv", 1, NULL);
    add_node("ux0:data/khrecoded/mods/alpha/rom/mv/802.mods", 0, "ALPHA802-DATA");
    add_node("ux0:data/khrecoded/mods/alpha/rom/nope.bin", 0, "X");
    add_node("ux0:data/khrecoded/mods/alpha/rom/ui", 1, NULL);
    add_node("ux0:data/khrecoded/mods/alpha/rom/ui/btl", 1, NULL);
    add_node("ux0:data/khrecoded/mods/alpha/rom/ui/btl/btl_en.p2", 0, "ALPHAP2");
    add_node("ux0:data/khrecoded/mods/_disabled", 1, NULL);
    add_node("ux0:data/khrecoded/mods/_disabled/rom", 1, NULL);
    add_node("ux0:data/khrecoded/mods/_disabled/rom/mv", 1, NULL);
    add_node("ux0:data/khrecoded/mods/_disabled/rom/mv/802.mods", 0, "DISABLED");
    add_node("ux0:data/khrecoded/mods/.hidden", 1, NULL);
    add_node("ux0:data/khrecoded/mods/.hidden/rom", 1, NULL);
    add_node("ux0:data/khrecoded/mods/.hidden/rom/mv", 1, NULL);
    add_node("ux0:data/khrecoded/mods/.hidden/rom/mv/802.mods", 0, "HIDDEN");
    add_node("ux0:data/khrecoded/mods/beta", 1, NULL);
    add_node("ux0:data/khrecoded/mods/beta/mod.txt", 0, "author=Someone\nname = Beta Mod\n");
    add_node("ux0:data/khrecoded/mods/beta/rom", 1, NULL);
    add_node("ux0:data/khrecoded/mods/beta/rom/mv", 1, NULL);
    add_node("ux0:data/khrecoded/mods/beta/rom/mv/802.mods", 0, "BETA802");
    add_node("ux0:data/khrecoded/mods/beta/rom/data", 1, NULL);
    add_node("ux0:data/khrecoded/mods/beta/rom/data/test.bin", 0, "BETA-TEST-FILE");
}

int main(void)
{
    setup_tree();
    kh_config.mods = 1;
    kh_config.avatar_local_tags = 0;

    kh_mod_init();
    assert(s_patch_count == 5);
    assert(strstr(s_log, "loaded 'Alpha Test' (2 files), version 1.2, by Tester") != NULL);
    assert(strstr(s_log, "loaded 'Beta Mod' (2 files), by Someone") != NULL);
    assert(strstr(s_log, "loaded 'zeta' (1 file)") != NULL);
    assert(strstr(s_log, "3 mods active, 3 file overrides") != NULL);
    assert(strstr(s_log, "overlay file") != NULL);
    assert(strstr(s_log, "no ROM file") != NULL); /* LOGV is on in this test */

    /* alpha: 802 then btl_en; beta: 802 override then test.bin (the test tree lists mv before
     * data); zeta: 802 override. Sorted folder order makes zeta's 802 the active one. */
    assert(s_patches[0].offset == 0x228 && patch_u32(0, 0) == 0x20000000 &&
           patch_u32(0, 1) == 0x2000000d);
    assert(s_patches[1].offset == 0x238 && patch_u32(1, 0) == 0x20001000 &&
           patch_u32(1, 1) == 0x20001007);
    assert(s_patches[2].offset == 0x228 && patch_u32(2, 0) == 0x20002000 &&
           patch_u32(2, 1) == 0x20002007);
    assert(s_patches[3].offset == 0x248 && patch_u32(3, 0) == 0x20003000 &&
           patch_u32(3, 1) == 0x2000300e);
    assert(s_patches[4].offset == 0x228 && patch_u32(4, 0) == 0x20004000 &&
           patch_u32(4, 1) == 0x20004007);
    const int latest_802 = last_patch(0x228);
    assert(latest_802 == 4 && patch_u32(latest_802, 0) == 0x20004000);
    assert(last_patch(0x2a0) < 0); /* overlay FAT entry is untouched */

    /* Resolved path lookups follow the last mod: 5=802, 7=btl_en, 9=test.bin; 20 untouched. */
    assert(s_override_count == 5);
    assert(s_overrides[4].id == 5 && s_overrides[4].offset == 0x20004000 &&
           s_overrides[4].size == 7);
    int last_btl = -1, last_test = -1;
    for (int i = 0; i < s_override_count; i++) {
        if (s_overrides[i].id == 7) last_btl = i;
        if (s_overrides[i].id == 9) last_test = i;
        assert(s_overrides[i].id != 20);
    }
    assert(last_btl >= 0 && s_overrides[last_btl].offset == 0x20001000 &&
           s_overrides[last_btl].size == 7);
    assert(last_test >= 0 && s_overrides[last_test].offset == 0x20003000 &&
           s_overrides[last_test].size == 14);

    uint8_t buf[64];
    assert(kh_mod_read(0x20004000, buf, 7) == 7 && !memcmp(buf, "ZETA802", 7));
    assert(kh_mod_read(0x20004002, buf, sizeof(buf)) == 5 && !memcmp(buf, "TA802", 5));
    assert(kh_mod_read(0x20001001, buf, 3) == 3 && !memcmp(buf, "LPH", 3));
    assert(kh_mod_read(0x20003000, buf, sizeof(buf)) == 14 &&
           !memcmp(buf, "BETA-TEST-FILE", 14));
    assert(kh_mod_read(0x20004000, buf, 7) == 7 && !memcmp(buf, "ZETA802", 7)); /* fd cache */
    assert(kh_mod_read(0x20000000, buf, 6) == -1); /* alpha's old 802 range was replaced */
    assert(kh_mod_read(0x1000, buf, 6) == -1);
    assert(kh_mod_read(0x20005000, buf, 6) == -1);
    assert(kh_mod_read(0xdeadbeefu, buf, 6) == -1);
    assert(kh_mod_read(0x20004000, NULL, 2) == 0);
    assert(kh_mod_read(0x20004000, buf, 0) == 0);

    /* Mod list API: load order, metadata, skipped files and conflicts. */
    assert(kh_mod_count() == 3);
    KhModInfo info;
    assert(kh_mod_get_info(0, &info) && !strcmp(info.name, "Alpha Test") &&
           !strcmp(info.folder, "alpha") && !strcmp(info.version, "1.2") &&
           !strcmp(info.author, "Tester") && info.files == 2 && info.rejected == 2 &&
           info.conflicts == 1);
    assert(kh_mod_get_info(1, &info) && !strcmp(info.name, "Beta Mod") &&
           info.files == 2 && info.rejected == 0 && info.conflicts == 1);
    assert(kh_mod_get_info(2, &info) && !strcmp(info.name, "zeta") &&
           info.files == 1 && info.conflicts == 1);
    assert(!kh_mod_get_info(-1, &info) && !kh_mod_get_info(3, &info));
    assert(kh_mod_conflict_count() == 1);
    KhModConflictInfo conflict;
    assert(kh_mod_get_conflict(0, &conflict) && !strcmp(conflict.rom_path, "/mv/802.mods") &&
           !strcmp(conflict.winner, "zeta") &&
           !strcmp(conflict.others, "Alpha Test, Beta Mod") && conflict.providers == 3);
    assert(!kh_mod_get_conflict(1, &conflict));

    /* Disabled in config: no patches and no virtual reads. */
    s_patch_count = 0;
    s_override_count = 0;
    s_log[0] = 0;
    kh_config.mods = 0;
    kh_mod_init();
    assert(s_patch_count == 0 && s_override_count == 0);
    assert(kh_mod_read(0x20004000, buf, 6) == -1);
    assert(kh_mod_count() == 0 && kh_mod_conflict_count() == 0);
    assert(strstr(s_log, "disabled") != NULL);
    assert(strstr(s_log, "active") == NULL);

    /* Re-enable after changing the config. */
    kh_config.mods = 1;
    s_log[0] = 0;
    kh_mod_init();
    assert(s_patch_count == 5 && s_override_count == 5);
    assert(strstr(s_log, "3 mods active, 3 file overrides") != NULL);
    assert(kh_mod_count() == 3 && kh_mod_conflict_count() == 1);

    puts("mod_test: scan order, metadata, disabled folders, FAT patches and virtual reads OK");
    return 0;
}

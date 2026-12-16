#include "nitro/romfs.h"
#include "rom.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Tiny synthetic dump file tables: /root.bin (id 0), /mv/802.mods (id 1), ov015 (id 2). */
static uint8_t s_image[0x800];

static void w16(uint32_t off, uint16_t v)
{
    s_image[off] = (uint8_t)v;
    s_image[off + 1] = (uint8_t)(v >> 8);
}

static void w32(uint32_t off, uint32_t v)
{
    s_image[off] = (uint8_t)v;
    s_image[off + 1] = (uint8_t)(v >> 8);
    s_image[off + 2] = (uint8_t)(v >> 16);
    s_image[off + 3] = (uint8_t)(v >> 24);
}

static void setup_image(void)
{
    memset(s_image, 0, sizeof(s_image));
    w32(0x40, 0x600); /* FNT */
    w32(0x44, 0x80);
    w32(0x48, 0x700); /* FAT */
    w32(0x4c, 24);
    w32(0x50, 0x500); /* overlay table */
    w32(0x54, 32);

    /* Root directory at FNT 0: subtable 0x20, first file id 0. */
    w32(0x600, 0x20);
    w16(0x604, 0);
    /* Subdirectory id 0xf001: subtable 0x40, first file id 1. */
    w32(0x608, 0x40);
    w16(0x60c, 1);

    uint8_t *root = s_image + 0x620;
    root[0] = 0x82; /* directory, name "mv" */
    root[1] = 'm';
    root[2] = 'v';
    root[3] = 0x01; /* subtable id 0xf001 */
    root[4] = 0xf0;
    root[5] = 8;    /* file "root.bin" */
    memcpy(root + 6, "root.bin", 8);
    root[14] = 0;

    uint8_t *mv = s_image + 0x640;
    mv[0] = 8;      /* file "802.mods" */
    memcpy(mv + 1, "802.mods", 8);
    mv[9] = 0;

    w32(0x700, 0x1000); w32(0x704, 0x1100); /* /root.bin */
    w32(0x708, 0x2000); w32(0x70c, 0x2080); /* /mv/802.mods */
    w32(0x710, 0x3000); w32(0x714, 0x3200); /* ov015 */

    w32(0x500, 15);    /* overlay id 15 -> ov015 */
    w32(0x518, 2);     /* file id 2 */
}

const uint8_t *rom_header(void)
{
    return s_image;
}

int rom_read(uint32_t offset, void *dst, uint32_t size)
{
    if (offset >= sizeof(s_image))
        return 0;
    if (size > sizeof(s_image) - offset)
        size = (uint32_t)(sizeof(s_image) - offset);
    memcpy(dst, s_image + offset, size);
    return (int)size;
}

int log_printf(const char *fmt, ...)
{
    (void)fmt;
    return 0;
}

int main(void)
{
    KhRomFile f;
    setup_image();
    kh_romfs_init();

    assert(kh_romfs_lookup_original("/root.bin", &f));
    assert(f.id == 0 && f.offset == 0x1000 && f.size == 0x100 &&
           f.fat_offset == 0x700 && !f.overlay);
    assert(kh_romfs_lookup_original("/mv/802.mods", &f));
    assert(f.id == 1 && f.offset == 0x2000 && f.size == 0x80 &&
           f.fat_offset == 0x708 && !f.overlay);
    assert(kh_romfs_lookup_original("ov015", &f));
    assert(f.id == 2 && f.offset == 0x3000 && f.size == 0x200 &&
           f.fat_offset == 0x710 && f.overlay);
    assert(!kh_romfs_lookup_original("/missing", &f));
    assert(!kh_romfs_lookup_original("/ov015", &f));

    uint32_t offset = 0, size = 0;
    assert(kh_romfs_find("/mv/802.mods", &offset, &size));
    assert(offset == 0x2000 && size == 0x80);

    /* Overrides change path lookups but not the original FAT snapshot. */
    kh_romfs_set_override(1, 0x20004000, 0x90);
    assert(kh_romfs_lookup("/mv/802.mods", &f));
    assert(f.id == 1 && f.offset == 0x20004000 && f.size == 0x90 &&
           f.fat_offset == 0x708 && !f.overlay);
    assert(kh_romfs_find("/mv/802.mods", &offset, &size));
    assert(offset == 0x20004000 && size == 0x90);
    assert(kh_romfs_lookup_original("/mv/802.mods", &f));
    assert(f.offset == 0x2000 && f.size == 0x80);

    kh_romfs_set_override(1, 0x20005000, 0x30);
    assert(kh_romfs_lookup("/mv/802.mods", &f));
    assert(f.offset == 0x20005000 && f.size == 0x30);
    assert(!kh_romfs_lookup("/root.bin", &f) || f.offset == 0x1000);

    kh_romfs_set_override(2, 0x20006000, 0x100);
    assert(kh_romfs_lookup("ov015", &f));
    assert(f.overlay && f.offset == 0x20006000 && f.size == 0x100);
    kh_romfs_set_override(999, 0x1000, 0x10); /* out-of-range id ignored */

    char desc[64];
    assert(kh_romfs_describe(0x20004000, desc, sizeof(desc))[0] != 0);
    assert(strstr(kh_romfs_describe(0x2000, desc, sizeof(desc)), "/mv/802.mods+0") != NULL);

    puts("romfs_test: FNT/FAT lookup, overlay flags and virtual overrides OK");
    return 0;
}

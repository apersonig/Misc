/* Names for ROM offsets from the cartridge's file system (FNT/FAT), for the log. */
#ifndef KH_NITRO_ROMFS_H
#define KH_NITRO_ROMFS_H

#include <stdint.h>

/* Read the FNT and FAT of the dump (after rom_open). */
void kh_romfs_init(void);

/* "path+offset" of the file holding ROM offset `off`, "file N+offset" for unnamed files
 * (overlays), "rom XXXXXXXX" outside every file. Returns buf. */
const char *kh_romfs_describe(uint32_t off, char *buf, int size);

/* The ROM offset and size of the file at `path` ("/mv/802.mods"); 0 when there is none. */
int kh_romfs_find(const char *path, uint32_t *offset, uint32_t *size);

typedef struct {
    uint32_t id;
    uint32_t offset, size;
    uint32_t fat_offset; /* ROM offset of this file's 8-byte FAT entry */
    int overlay;         /* 1 for files listed in the ARM9 overlay table */
} KhRomFile;

/* Full lookup: path, size (with any active mod override), FAT entry and overlay flag. */
int kh_romfs_lookup(const char *path, KhRomFile *out);
/* Same lookup, but the offset and size always come from the unmodified FAT. */
int kh_romfs_lookup_original(const char *path, KhRomFile *out);
/* Send future kh_romfs_lookup/kh_romfs_find calls for file `id` to a virtual ROM range.
 * The mod loader calls this after patching the file's FAT entry. */
void kh_romfs_set_override(uint32_t id, uint32_t offset, uint32_t size);

#endif

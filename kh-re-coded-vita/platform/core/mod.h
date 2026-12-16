/* Data-file mods from ux0:data/khrecoded/mods/<mod>/rom/<NitroFS path>.
 *
 * At boot, each mod file is given a private virtual ROM range and the dump's FAT entry for
 * that path is patched to point at it. The dump itself is never written. Overlay files
 * (ov000..ov104) are rejected because overlay code is linked into the VPK. */
#ifndef KH_MOD_H
#define KH_MOD_H

#include <stdint.h>

#define KH_MOD_NAME_MAX 64
#define KH_MOD_FOLDER_MAX 48
#define KH_MOD_VERSION_MAX 24
#define KH_MOD_AUTHOR_MAX 48
#define KH_MOD_PATH_MAX 128
#define KH_MOD_OTHERS_MAX 192

typedef struct {
    char name[KH_MOD_NAME_MAX];
    char folder[KH_MOD_FOLDER_MAX];
    char version[KH_MOD_VERSION_MAX];
    char author[KH_MOD_AUTHOR_MAX];
    int files;       /* ROM files replaced */
    int rejected;    /* files skipped (overlay, unknown path, too large, limit) */
    int conflicts;   /* active files also provided by another mod */
} KhModInfo;

typedef struct {
    char rom_path[KH_MOD_PATH_MAX];
    char winner[KH_MOD_NAME_MAX];
    char others[KH_MOD_OTHERS_MAX]; /* other mods that provided the file, comma separated */
    int providers;
} KhModConflictInfo;

/* Read the mods folder and patch the FAT. Call after kh_romfs_init(), before the game reads
 * any ROM data. Does nothing when config mods = 0. */
void kh_mod_init(void);

/* Bytes read when `offset` lies in an active mod file's virtual range, clamped to that file;
 * -1 when `offset` is not virtual (the caller must read the dump). */
int kh_mod_read(uint32_t offset, void *dst, uint32_t size);

/* Active mods in load order (folder-name order). Index 0 loads first. */
int kh_mod_count(void);
int kh_mod_get_info(int index, KhModInfo *out);
/* Files provided by more than one mod. The later mod wins. */
int kh_mod_conflict_count(void);
int kh_mod_get_conflict(int index, KhModConflictInfo *out);

#endif

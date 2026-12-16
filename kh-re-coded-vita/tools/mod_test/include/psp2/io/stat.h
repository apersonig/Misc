#ifndef KH_TEST_PSP2_IO_STAT_H
#define KH_TEST_PSP2_IO_STAT_H

#include <psp2/types.h>
#include <stdint.h>

enum {
    SCE_S_IFDIR = 0010000,
    SCE_S_IFREG = 0020000,
    SCE_S_IFMT = 0170000,
};
#define SCE_S_ISDIR(m) (((m) & SCE_S_IFMT) == SCE_S_IFDIR)
#define SCE_S_ISREG(m) (((m) & SCE_S_IFMT) == SCE_S_IFREG)

typedef struct SceIoStat {
    int st_mode;
    int64_t st_size;
} SceIoStat;

int sceIoGetstat(const char *file, SceIoStat *stat);
int sceIoMkdir(const char *dir, int mode);

#endif

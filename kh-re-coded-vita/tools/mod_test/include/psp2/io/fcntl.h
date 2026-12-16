#ifndef KH_TEST_PSP2_IO_FCNTL_H
#define KH_TEST_PSP2_IO_FCNTL_H

#include <psp2/types.h>
#include <stdint.h>

enum {
    SCE_O_RDONLY = 0x0001,
    SCE_O_WRONLY = 0x0002,
    SCE_O_CREAT = 0x0200,
    SCE_O_TRUNC = 0x0400,
    SCE_O_EXCL = 0x0800,
};

SceUID sceIoOpen(const char *path, int flags, int mode);
int sceIoClose(SceUID fd);
int sceIoRead(SceUID fd, void *data, unsigned int size);
int sceIoWrite(SceUID fd, const void *data, unsigned int size);
int sceIoPread(SceUID fd, void *data, unsigned int size, int64_t offset);

#endif

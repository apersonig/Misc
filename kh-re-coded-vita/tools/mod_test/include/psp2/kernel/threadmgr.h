#ifndef KH_TEST_PSP2_KERNEL_THREADMGR_H
#define KH_TEST_PSP2_KERNEL_THREADMGR_H

#include <psp2/types.h>

SceUID sceKernelCreateMutex(const char *name, unsigned int attr, int initial_count,
                            void *option);
int sceKernelLockMutex(SceUID mutex, int count, unsigned int *timeout);
int sceKernelUnlockMutex(SceUID mutex, int count);

#endif

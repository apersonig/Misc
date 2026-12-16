#ifndef FAKE_PSP2_SYSMODULE_H
#define FAKE_PSP2_SYSMODULE_H
enum { SCE_SYSMODULE_NET = 0x0b };
#define SCE_SYSMODULE_LOADED 0
int sceSysmoduleIsLoaded(int id);
int sceSysmoduleLoadModule(int id);
#endif

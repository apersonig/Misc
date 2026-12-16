#include "save_file.h"

#include "log.h"
#include "paths.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is_file(const char *path)
{
    SceIoStat st;
    return sceIoGetstat(path, &st) >= 0 && SCE_S_ISREG(st.st_mode);
}

int kh_save_file_exists(void)
{
    return is_file(KH_SAVE_PATH);
}

int kh_save_backup_exists(void)
{
    return is_file(KH_SAVE_BACKUP_PATH);
}

/* Copy src over dst through dst.tmp and rotate dst to dst.old first, so an interrupted
 * write leaves either the old or the new file whole. */
static int copy_file(const char *src, const char *dst)
{
    char tmp[256], old[256];
    enum { CHUNK = 16 * 1024 };
    uint8_t *buf;
    int64_t total = 0;
    int result = KH_SAVE_FILE_IO_ERROR;

    if (!is_file(src)) {
        LOG("save: copy source %s is missing", src);
        return KH_SAVE_FILE_NO_SAVE;
    }
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", dst) >= (int)sizeof(tmp) ||
        snprintf(old, sizeof(old), "%s.old", dst) >= (int)sizeof(old)) {
        LOG("save: path is too long");
        return KH_SAVE_FILE_IO_ERROR;
    }
    buf = malloc(CHUNK);
    if (!buf)
        return KH_SAVE_FILE_IO_ERROR;

    const SceUID in = sceIoOpen(src, SCE_O_RDONLY, 0);
    if (in < 0) {
        LOG("save: cannot open %s (%08x)", src, (unsigned)in);
        free(buf);
        return KH_SAVE_FILE_IO_ERROR;
    }
    const SceUID out = sceIoOpen(tmp, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (out < 0) {
        LOG("save: cannot create %s (%08x)", tmp, (unsigned)out);
        sceIoClose(in);
        free(buf);
        return KH_SAVE_FILE_IO_ERROR;
    }
    for (;;) {
        const int n = sceIoRead(in, buf, CHUNK);
        if (n < 0) {
            LOG("save: read error on %s (%08x)", src, (unsigned)n);
            goto done;
        }
        if (!n)
            break;
        int off = 0;
        while (off < n) {
            const int w = sceIoWrite(out, buf + off, (unsigned)(n - off));
            if (w <= 0) {
                LOG("save: short write on %s (%08x)", tmp, (unsigned)w);
                goto done;
            }
            off += w;
        }
        total += n;
    }
    sceIoSyncByFd(out, 0);
    result = KH_SAVE_FILE_OK;
done:
    sceIoClose(in);
    sceIoClose(out);
    free(buf);
    if (result != KH_SAVE_FILE_OK) {
        sceIoRemove(tmp);
        return result;
    }
    if (is_file(dst)) {
        sceIoRemove(old);
        if (sceIoRename(dst, old) < 0) {
            LOG("save: cannot rotate %s to %s", dst, old);
            sceIoRemove(tmp);
            return KH_SAVE_FILE_IO_ERROR;
        }
    }
    if (sceIoRename(tmp, dst) < 0) {
        LOG("save: cannot rename %s to %s", tmp, dst);
        if (is_file(old))
            sceIoRename(old, dst);
        sceIoRemove(tmp);
        return KH_SAVE_FILE_IO_ERROR;
    }
    LOG("save: copied %s to %s (%lld bytes)", src, dst, (long long)total);
    return KH_SAVE_FILE_OK;
}

int kh_save_backup_create(void)
{
    if (!is_file(KH_SAVE_PATH)) {
        LOG("save: no %s to back up", KH_SAVE_PATH);
        return KH_SAVE_FILE_NO_SAVE;
    }
    return copy_file(KH_SAVE_PATH, KH_SAVE_BACKUP_PATH);
}

int kh_save_backup_restore(void)
{
    if (!is_file(KH_SAVE_BACKUP_PATH)) {
        LOG("save: no backup at %s", KH_SAVE_BACKUP_PATH);
        return KH_SAVE_FILE_NO_BACKUP;
    }
    return copy_file(KH_SAVE_BACKUP_PATH, KH_SAVE_PATH);
}

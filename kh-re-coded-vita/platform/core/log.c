#include "log.h"

#include "paths.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static SceUID s_fd = -1;
static SceUID s_lock = -1;

/* the last lines, for the on-screen console */
#define RING_LINES 64
#define RING_WIDTH 96
static char s_ring[RING_LINES][RING_WIDTH];
static volatile unsigned s_ring_count;

/* Lines are gathered here and written out when it fills, on log_flush (the 10 s reports, the
 * watchdog, traces) and before a fault report: one sceIoWrite costs milliseconds on the memory
 * card, and a line each slowed the loads that log every cartridge read down. */
#define BUF_SIZE (32 * 1024)
static char s_buf[BUF_SIZE];
static int s_len;

static void buf_out(void)
{
    if (s_len && s_fd >= 0)
        sceIoWrite(s_fd, s_buf, s_len);
    s_len = 0;
}

void log_init(const char *dir)
{
    char path[256], prev[256];
    snprintf(path, sizeof(path), "%s/log.txt", dir);
    snprintf(prev, sizeof(prev), "%s/log_prev.txt", dir);
    sceIoRemove(prev);
    sceIoRename(path, prev);
    s_fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    s_lock = sceKernelCreateMutex("kh_log", 0, 0, NULL);
}

static void log_vprintf(const char *prefix, const char *fmt, va_list ap)
{
    char buf[1024];
    int n;
    unsigned int ms = (unsigned int)(sceKernelGetProcessTimeWide() / 1000);

    n = snprintf(buf, sizeof(buf), "[%7u.%03u] %s", ms / 1000, ms % 1000, prefix);
    n += vsnprintf(buf + n, sizeof(buf) - n, fmt, ap);
    if (n >= (int)sizeof(buf) - 1)
        n = sizeof(buf) - 2;
    if (buf[n - 1] != '\n')
        buf[n++] = '\n';

    if (s_lock >= 0)
        sceKernelLockMutex(s_lock, 1, NULL);
    if (s_len + n > BUF_SIZE)
        buf_out();
    memcpy(s_buf + s_len, buf, n);
    s_len += n;
    {
        char *line = s_ring[s_ring_count % RING_LINES];
        int len = n - 1 < RING_WIDTH - 1 ? n - 1 : RING_WIDTH - 1;
        memcpy(line, buf, len);
        line[len] = 0;
        s_ring_count++;
    }
    if (s_lock >= 0)
        sceKernelUnlockMutex(s_lock, 1);
}

void log_printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    log_vprintf("", fmt, ap);
    va_end(ap);
}

/* KH_TRACE in the decomp (nitro/kh_hw.h): boot milestones, synced at once so that the last
 * one reached survives a freeze or a crash. */
int kh_log_verbose;

void kh_trace(const char *fmt, ...)
{
    va_list ap;
    if (!kh_log_verbose)
        return;
    va_start(ap, fmt);
    log_vprintf("trace: ", fmt, ap);
    va_end(ap);
}

void kh_trace_always(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    log_vprintf("trace: ", fmt, ap);
    va_end(ap);
}

void log_flush(void)
{
    if (s_lock >= 0)
        sceKernelLockMutex(s_lock, 1, NULL);
    buf_out();
    if (s_lock >= 0)
        sceKernelUnlockMutex(s_lock, 1);
    if (s_fd >= 0)
        sceIoSyncByFd(s_fd, 0);
}

/* The fault handler's path: no lock (the faulting thread may hold it), what is buffered first. */
void log_write_raw(const char *buf, int len)
{
    if (s_fd >= 0) {
        buf_out();
        sceIoWrite(s_fd, buf, len);
        sceIoSyncByFd(s_fd, 0);
    }
}

int log_recent(int back, char *out, int size)
{
    unsigned count = s_ring_count;
    if (back < 0 || (unsigned)back >= count || back >= RING_LINES)
        return 0;
    if (s_lock >= 0)
        sceKernelLockMutex(s_lock, 1, NULL);
    snprintf(out, size, "%s", s_ring[(count - 1 - back) % RING_LINES]);
    if (s_lock >= 0)
        sceKernelUnlockMutex(s_lock, 1);
    return 1;
}

static void copy_log_into(SceUID out, const char *label, const char *path)
{
    char buf[8192];
    SceUID in = sceIoOpen(path, SCE_O_RDONLY, 0);
    const char *head = "\n=== ";
    sceIoWrite(out, head, (unsigned)strlen(head));
    sceIoWrite(out, label, (unsigned)strlen(label));
    sceIoWrite(out, " ===\n", 5);
    if (in >= 0) {
        for (;;) {
            const int n = sceIoRead(in, buf, sizeof(buf));
            if (n <= 0)
                break;
            sceIoWrite(out, buf, (unsigned)n);
        }
        sceIoClose(in);
    } else {
        const char *none = "(no log file)\n";
        sceIoWrite(out, none, (unsigned)strlen(none));
    }
}

int kh_log_export(char *out_path, unsigned long out_size)
{
    char path[160];
    SceUID out = -1;
    SceDateTime now = { 0 };

    log_flush();
    sceIoMkdir(KH_LOGS_DIR, 0777);
    sceRtcGetCurrentClockLocalTime(&now);
    if (!now.year) {
        const unsigned sec = (unsigned)(sceKernelGetProcessTimeWide() / 1000000);
        snprintf(path, sizeof(path), KH_LOGS_DIR "/khrecoded-%u-%u.log", sec / 3600,
                 sec % 3600);
        out = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    } else {
        for (int suffix = 0; suffix < 100; suffix++) {
            if (suffix)
                snprintf(path, sizeof(path), KH_LOGS_DIR "/khrecoded-%04u%02u%02u-%02u%02u%02u-%d.log",
                         (unsigned)now.year, (unsigned)now.month, (unsigned)now.day,
                         (unsigned)now.hour, (unsigned)now.minute, (unsigned)now.second, suffix);
            else
                snprintf(path, sizeof(path), KH_LOGS_DIR "/khrecoded-%04u%02u%02u-%02u%02u%02u.log",
                         (unsigned)now.year, (unsigned)now.month, (unsigned)now.day,
                         (unsigned)now.hour, (unsigned)now.minute, (unsigned)now.second);
            out = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_EXCL, 0777);
            if (out >= 0 || suffix == 99)
                break;
        }
    }
    if (out < 0) {
        LOG("logs: cannot create export file (%08x)", (unsigned)out);
        return -1;
    }
    {
        char stamp[96];
        snprintf(stamp, sizeof(stamp), "khrecoded-vita log export, %04u-%02u-%02u %02u:%02u:%02u\n",
                 (unsigned)now.year, (unsigned)now.month, (unsigned)now.day,
                 (unsigned)now.hour, (unsigned)now.minute, (unsigned)now.second);
        sceIoWrite(out, stamp, (unsigned)strlen(stamp));
    }
    copy_log_into(out, "PREVIOUS RUN", KH_DATA_DIR "/log_prev.txt");
    copy_log_into(out, "CURRENT RUN", KH_DATA_DIR "/log.txt");
    sceIoSyncByFd(out, 0);
    sceIoClose(out);
    if (out_path && out_size) {
        const unsigned long n = strlen(path);
        if (n < out_size) {
            memcpy(out_path, path, n + 1);
        } else if (out_size > 1) {
            memcpy(out_path, path, out_size - 1);
            out_path[out_size - 1] = 0;
        }
    }
    LOG("logs: exported to %s", path);
    return 0;
}

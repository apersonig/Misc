/* Fault reporting through kubridge (optional plugin): data aborts, prefetch aborts and undefined
 * instructions are written to the log with every register before the default handler takes
 * the process down (and the system writes its core dump).
 *
 * A short readable report is also drawn on the display with a plain framebuffer, including the
 * faulting overlay. The game holds the report for 30 seconds or until Cross/Circle/Start.
 *
 * The log line carries the run-time address of main(), because the eboot is relocated when it
 * loads: tools/symbolize.py uses it to map PC/LR back to the ELF and to file and line.
 * Without the plugin kuKernelRegisterExceptionHandler resolves to a weak stub and this is a
 * no-op. */
#include <stdint.h>
#include "fault.h"

#include "log.h"
#ifdef KH_WITH_GAME
#include "nitro/overlay.h"
#endif
#include "textscreen.h"

#include <kubridge.h>
#include <psp2/vshbridge.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/modulemgr.h>
#include <stdio.h>
#include <string.h>

extern int main(void);
extern void kh_script_trace_dump(void);

static KuKernelExceptionHandler s_prev[3];
static uintptr_t code_base;
static size_t code_size;
static volatile int s_fault_active;
static volatile int s_screen_active;

int kh_fault_active(void)
{
    return s_fault_active;
}

static void show_fault_screen(const char *kind, KuKernelExceptionContext *c, const char *thread,
                              int overlay, const char *loaded)
{
    char line[KH_TEXT_SCREEN_COLS + 1];
    int row = 0;
    if (__atomic_exchange_n(&s_screen_active, 1, __ATOMIC_ACQ_REL))
        return;
    __atomic_store_n(&s_fault_active, 1, __ATOMIC_RELEASE);
    /* Let the display loop finish its present and see kh_fault_active(). */
    sceKernelDelayThread(150000);

    kh_textscreen_clear(0xff101010u);
    if (overlay >= 0)
        snprintf(line, sizeof(line), "GAME CRASH: %s in overlay ov%03d", kind, overlay);
    else
        snprintf(line, sizeof(line), "GAME CRASH: %s in main code", kind);
    kh_textscreen_text(0, row++, line, 0xffffffffu);
    kh_textscreen_text(0, row++,
        "The port stopped and wrote a crash report to the log.", 0xffb0b0b0u);
    row++;
    snprintf(line, sizeof(line), "PC  0x%08x   LR  0x%08x", (unsigned)c->pc, (unsigned)c->lr);
    kh_textscreen_text(0, row++, line, 0xffffffffu);
    snprintf(line, sizeof(line), "FAR 0x%08x   FSR 0x%08x", (unsigned)c->FAR, (unsigned)c->FSR);
    kh_textscreen_text(0, row++, line, 0xffffffffu);
    snprintf(line, sizeof(line), "Thread: %.45s", thread && thread[0] ? thread : "?");
    kh_textscreen_text(0, row++, line, 0xffb0b0b0u);
    if (overlay >= 0)
        snprintf(line, sizeof(line), "Overlay: ov%03d", overlay);
    else
        snprintf(line, sizeof(line), "Overlay: main (no overlay at PC/LR)");
    kh_textscreen_text(0, row++, line, 0xffffffffu);
    snprintf(line, sizeof(line), "Loaded: %.50s", loaded && loaded[0] ? loaded : "none");
    kh_textscreen_text(0, row++, line, 0xffb0b0b0u);
    snprintf(line, sizeof(line), "main: 0x%08x", (unsigned)(uintptr_t)main);
    kh_textscreen_text(0, row++, line, 0xffb0b0b0u);
    row = KH_TEXT_SCREEN_ROWS - 4;
    kh_textscreen_text(0, row++, "Log: ux0:data/khrecoded/log.txt", 0xffb0b0b0u);
    kh_textscreen_text(0, row++, "Use Port Menu > Export logs to copy it.", 0xffb0b0b0u);
    kh_textscreen_text(0, row++, "Press Cross, Circle or Start to exit (or wait 30 s).", 0xffffffffu);
    kh_textscreen_present();
    kh_textscreen_wait(30000);
}

static void report(KuKernelExceptionContext *c)
{
    static const char *const kinds[] = { "data abort", "prefetch abort", "undefined instruction" };
    static uint32_t s_last_pc, s_repeats;
    char buf[512], loaded[192];
    SceKernelThreadInfo ti = { .size = sizeof(ti) };
    int n;

    /* a fault the default handler returns from is retried: report it a few times, not forever */
    if (c->pc == s_last_pc && ++s_repeats >= 3) {
        if (s_repeats == 3)
            LOG("fault: pc=%08x keeps faulting; not reporting it again", (unsigned)c->pc);
        return;
    }
    if (c->pc != s_last_pc)
        s_last_pc = c->pc, s_repeats = 0;
    sceKernelGetThreadInfo(sceKernelGetThreadId(), &ti);
#ifdef KH_WITH_GAME
    int overlay = kh_overlay_by_address(c->pc);
    if (overlay < 0)
        overlay = kh_overlay_by_address(c->lr);
    kh_overlay_loaded_list(loaded, sizeof(loaded));
#else
    int overlay = -1;
    snprintf(loaded, sizeof(loaded), "none");
#endif
    if (overlay >= 0)
        snprintf(buf, sizeof(buf), "  overlay=ov%03d loaded=%s\n", overlay, loaded);
    else
        snprintf(buf, sizeof(buf), "  overlay=main loaded=%s\n", loaded);
    const size_t used = strlen(buf);
    const int added = snprintf(buf + used, sizeof(buf) - used,
                 "FAULT %s in thread %s: pc=%08x lr=%08x sp=%08x far=%08x fsr=%08x main=%08x\n"
                 "  r0=%08x r1=%08x r2=%08x r3=%08x r4=%08x r5=%08x r6=%08x r7=%08x\n"
                 "  r8=%08x r9=%08x r10=%08x r11=%08x r12=%08x spsr=%08x\n",
                 c->exceptionType < 3 ? kinds[c->exceptionType] : "exception", ti.name,
                 (unsigned)c->pc, (unsigned)c->lr, (unsigned)c->sp, (unsigned)c->FAR,
                 (unsigned)c->FSR, (unsigned)(uintptr_t)main, (unsigned)c->r0, (unsigned)c->r1,
                 (unsigned)c->r2, (unsigned)c->r3, (unsigned)c->r4, (unsigned)c->r5,
                 (unsigned)c->r6, (unsigned)c->r7, (unsigned)c->r8, (unsigned)c->r9,
                 (unsigned)c->r10, (unsigned)c->r11, (unsigned)c->r12, (unsigned)c->SPSR);
    const size_t avail = sizeof(buf) - 1 - used;
    n = (int)(used + (added < 0 ? 0u : (size_t)added > avail ? avail : (size_t)added));
    log_write_raw(buf, n);
    /* the top of the stack: the return addresses in it give the callers (symbolize.py picks
     * the words that point into the code) */
    {
        const uint32_t *sp = (const uint32_t *)(uintptr_t)(c->sp & ~3u);
        const uintptr_t top = (uintptr_t)ti.stack + (uintptr_t)ti.stackSize;
        int words = 128, i, j;
        if ((uintptr_t)sp < (uintptr_t)ti.stack || (uintptr_t)sp >= top)
            words = 0; /* sp is not in this thread's stack: do not touch it */
        else if ((top - (uintptr_t)sp) / 4 < (uintptr_t)words)
            words = (int)((top - (uintptr_t)sp) / 4);
        for (i = 0; i + 8 <= words; i += 8) {
            n = snprintf(buf, sizeof(buf), "  stack+%03x:", i * 4);
            for (j = 0; j < 8; j++)
                n += snprintf(buf + n, sizeof(buf) - n, " %08x", (unsigned)sp[i + j]);
            buf[n++] = '\n';
            log_write_raw(buf, n);
        }
    }
    kh_script_trace_dump(); /* the script commands that led here (script_trace.c) */
    show_fault_screen(c->exceptionType < 3 ? kinds[c->exceptionType] : "exception", c, ti.name,
                      overlay, loaded);
}

/* A call through a NULL pointer: on the DS address 0 is the ITCM mirror, where code sits, so
 * the game's own slips of that kind (Ov025_TickTagTrackerNodes's uninitialised `swap`) run
 * something harmless and come back. Here the jump is made to return at once, as an empty
 * function would; each call site is logged once. */
static int null_call(KuKernelExceptionContext *c)
{
    static uint32_t s_seen[16];
    uint32_t i;
    if (c->exceptionType != 1 || c->pc >= 0x1000 || c->lr < 0x80000000u)
        return 0;
    for (i = 0; i < 16 && s_seen[i] && s_seen[i] != c->lr; i++)
        ;
    if (i < 16 && !s_seen[i]) {
        s_seen[i] = c->lr;
        LOG("fault: call to %08x from lr=%08x (main=%08x) returned as a no-op", (unsigned)c->pc,
            (unsigned)c->lr, (unsigned)(uintptr_t)main);
    }
    c->r0 = 0;
    c->SPSR = (c->SPSR & ~0x20u) | ((c->lr & 1) << 5); /* back in the caller's ARM/Thumb state */
    c->pc = c->lr & ~1u;
    return 1;
}

#define HANDLER(i)                                                                 \
    static void handler##i(KuKernelExceptionContext *c)                            \
    {                                                                              \
        if (null_call(c))                                                          \
            return;                                                                \
        report(c);                                                                 \
        if (s_prev[i])                                                             \
            s_prev[i](c);                                                          \
    }
HANDLER(0)
HANDLER(1)
HANDLER(2)

void fault_init(void)
{
    static const KuKernelExceptionHandler h[3] = { handler0, handler1, handler2 };
    int i, ok = 0, search[2] = { 0, 0 };
    /* kubridge is optional (crash reports only). Without the plugin its weak import does not
     * return an error as fault.c assumed: the call jumps to address 0 and the port died at boot
     * (GitHub issue, v0.1.0). Asked for by name first. */
    SceKernelModuleInfo info = { .size = sizeof(info) };
    SceUID module = sceKernelGetModuleIdByAddr((void *)main);
    if (module >= 0 && sceKernelGetModuleInfo(module, &info) == 0) {
        code_base = (uintptr_t)info.segments[0].vaddr;
        code_size = info.segments[0].memsz;
    }
    if (_vshKernelSearchModuleByName("kubridge", search) < 0) {
        LOG("fault: kubridge not loaded, no crash reports (main=%08x)", (unsigned)(uintptr_t)main);
        return;
    }
    for (i = 0; i < 3; i++)
        ok += kuKernelRegisterExceptionHandler(i, h[i], &s_prev[i], NULL) >= 0;
    LOG("fault: %s (main=%08x)", ok == 3 ? "kubridge handlers installed" : "kubridge not available",
        (unsigned)(uintptr_t)main);
}

/* Whether a is an address in the eboot's code (the main module's .text through the overlays'),
 * for game code that is about to call a value it computed. */
int kh_is_code(unsigned long a)
{
    return a - code_base < code_size && !(a & 3);
}

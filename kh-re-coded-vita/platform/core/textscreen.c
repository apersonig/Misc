#include "textscreen.h"

#include "font8x8.h"
#include "log.h"

#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <string.h>

#define SCREEN_W 960
#define SCREEN_H 544
#define CELL 16
#define FB_BYTES (SCREEN_W * SCREEN_H * 4)

static SceUID s_mem = -1;
static uint32_t *s_fb;

int kh_textscreen_ready(void)
{
    return s_fb != NULL;
}

int kh_textscreen_init(void)
{
    void *p = NULL;
    if (s_fb)
        return 1;
    s_mem = sceKernelAllocMemBlock("kh_textscreen", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
                                   FB_BYTES, NULL);
    if (s_mem < 0 ||
        sceKernelGetMemBlockBase(s_mem, &p) < 0 || !p) {
        LOG("setup screen: cannot allocate framebuffer (%08x)", (unsigned)s_mem);
        return 0;
    }
    s_fb = p;
    return 1;
}

static int ensure(void)
{
    return kh_textscreen_init();
}

void kh_textscreen_clear(uint32_t color)
{
    if (!ensure())
        return;
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        s_fb[i] = color;
}

void kh_textscreen_text(int col, int row, const char *text, uint32_t color)
{
    if (!s_fb || !text || row < 0 || row >= KH_TEXT_SCREEN_ROWS)
        return;
    for (; *text && col < KH_TEXT_SCREEN_COLS; text++, col++) {
        unsigned char c = (unsigned char)*text;
        const uint8_t *glyph = font8x8_basic[(c >= 0x20 && c < 0x80) ? c - 0x20 : '?' - 0x20];
        if (col < 0)
            continue;
        for (int gy = 0; gy < 8; gy++)
            for (int gx = 0; gx < 8; gx++)
                if (glyph[gy] & (1 << gx)) {
                    uint32_t *p = &s_fb[(row * CELL + gy * 2) * SCREEN_W + col * CELL + gx * 2];
                    p[0] = color;
                    p[1] = color;
                    p[SCREEN_W] = color;
                    p[SCREEN_W + 1] = color;
                }
    }
}

void kh_textscreen_present(void)
{
    if (!ensure())
        return;
    SceDisplayFrameBuf fb = {
        .size = sizeof(fb),
        .base = s_fb,
        .pitch = SCREEN_W,
        .pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8,
        .width = SCREEN_W,
        .height = SCREEN_H,
    };
    int r = sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
    if (r < 0) {
        LOG("setup screen: sceDisplaySetFrameBuf failed (%08x)", (unsigned)r);
        return;
    }
    sceDisplayWaitSetFrameBuf();
}

void kh_textscreen_wait(int timeout_ms)
{
    SceCtrlData pad;
    uint64_t start = sceKernelGetProcessTimeWide();
    uint64_t deadline = timeout_ms > 0 ? start + (uint64_t)timeout_ms * 1000 : 0;
    /* Ignore buttons already held when the screen appeared. */
    while (sceKernelGetProcessTimeWide() < start + 250000)
        sceKernelDelayThread(10000);
    for (;;) {
        if (sceCtrlPeekBufferPositive(0, &pad, 1) > 0 &&
            (pad.buttons & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE | SCE_CTRL_START)))
            return;
        if (deadline && sceKernelGetProcessTimeWide() >= deadline)
            return;
        sceKernelDelayThread(30000);
    }
}

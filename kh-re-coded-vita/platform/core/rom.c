#include "rom.h"

#include "log.h"
#include "mod.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <psp2/kernel/processmgr.h>
#include <string.h>
#include <psp2/kernel/sysmem.h>

static SceUID s_fd = -1;
static void ahead_start(const char *path);
static SceUID s_lock = -1;
static uint8_t s_header[0x200];

RomStatus rom_open(const char *path)
{
    SceIoStat st;

    if (sceIoGetstat(path, &st) < 0 || (s_fd = sceIoOpen(path, SCE_O_RDONLY, 0)) < 0) {
        LOG("rom: %s not found", path);
        return ROM_MISSING;
    }
    if ((uint64_t)st.st_size != ROM_EXPECTED_SIZE) {
        LOG("rom: size %lld, expected %u", (long long)st.st_size, ROM_EXPECTED_SIZE);
        sceIoClose(s_fd);
        s_fd = -1;
        return ROM_WRONG_SIZE;
    }
    sceIoPread(s_fd, s_header, sizeof(s_header), 0);
    if (memcmp(s_header + 0x0c, ROM_GAMECODE, 4) != 0) {
        LOG("rom: gamecode %.4s, expected %s", (const char *)s_header + 0x0c, ROM_GAMECODE);
        sceIoClose(s_fd);
        s_fd = -1;
        return ROM_WRONG_GAME;
    }
    s_lock = sceKernelCreateMutex("kh_rom", 0, 0, NULL);
    ahead_start(path);
    LOG("rom: ok (%.12s %.4s, any SHA-1 accepted)", (const char *)s_header,
        (const char *)s_header + 0x0c);
    return ROM_OK;
}

/* ---- read cache -------------------------------------------------------------------------
 * The game reads the cartridge in small pieces (512-byte pages, 128-byte save chunks...), and
 * every sceIoPread on the memory card costs milliseconds whatever its size: loading the title
 * screen's 120 KiB took 1.5 s at ~6 ms a page. Reads are served from aligned 64 KiB blocks kept
 * in an LRU cache; reads of 128 KiB or more go straight to the file.
 *
 * 0.5.6: 256 blocks (16 MiB, from 16), and a thread that reads ahead. A block missed right
 * after the one before it was read (a file read through) has the next AHEAD blocks read by
 * that thread while the game copies this one; the first read of each of those keeps the
 * window AHEAD blocks ahead. Before, every 64 KiB of a file a new area loads stopped the
 * game's thread ~6.6 ms (0.5.5's log: 139 file reads, 913 ms, in the 10 s a fight began). */

#define BLOCK_SHIFT 16
#define BLOCK_SIZE (1u << BLOCK_SHIFT)
#define BLOCKS_MAX 256
#define BLOCKS_MIN 16
#define DIRECT_MIN (128u * 1024u)
#define AHEAD 4
#define QUEUE 32

enum { B_EMPTY, B_READY, B_LOADING };

typedef struct {
    uint32_t base;  /* block offset, or 0xffffffff when empty */
    uint32_t len;   /* valid bytes */
    uint32_t used;  /* LRU stamp */
    uint8_t state;  /* B_* */
    uint8_t ahead;  /* read ahead and not used yet */
} Block;

static Block s_block[BLOCKS_MAX];
static uint8_t *s_block_data;
static int s_blocks;
static uint32_t s_stamp;
static RomStats s_stats;
static volatile uint32_t s_total_io_us, s_total_io_calls, s_total_wait_us; /* since the start */
static uint32_t s_last_end = 0xffffffffu; /* where the last read ended */
static SceUID s_fd_ahead = -1, s_sema = -1;
static uint32_t s_queue[QUEUE];
static int s_q_head, s_q_len;

static void cache_init(void)
{
    int i;
    /* outside newlib's heap (the game's arenas): a memory block of its own */
    for (s_blocks = BLOCKS_MAX; s_blocks >= BLOCKS_MIN; s_blocks /= 2) {
        const SceUID mb = sceKernelAllocMemBlock("kh_rom_cache", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,
                                                 (SceSize)s_blocks * BLOCK_SIZE, NULL);
        void *p = NULL;
        if (mb >= 0 && sceKernelGetMemBlockBase(mb, &p) >= 0 && p) {
            s_block_data = p;
            break;
        }
    }
    if (!s_block_data)
        s_blocks = 0;
    for (i = 0; i < BLOCKS_MAX; i++) {
        s_block[i].base = 0xffffffffu;
        s_block[i].state = B_EMPTY;
    }
    s_stamp = 1;
    LOG("rom: read cache of %d blocks of %u KiB, read-ahead %s", s_blocks, BLOCK_SIZE / 1024,
        s_sema >= 0 ? "on" : "off");
}

static int block_find(uint32_t base)
{
    int i;
    for (i = 0; i < s_blocks; i++)
        if (s_block[i].base == base && s_block[i].state != B_EMPTY)
            return i;
    return -1;
}

/* the least recently used block not being read, -1 if every one is */
static int block_victim(void)
{
    int i, v = -1;
    for (i = 0; i < s_blocks; i++) {
        if (s_block[i].state == B_LOADING)
            continue;
        if (s_block[i].state == B_EMPTY)
            return i;
        if (v < 0 || s_block[i].used < s_block[v].used)
            v = i;
    }
    return v;
}

/* a block for the read-ahead thread (s_lock held) */
static void ahead_queue(uint32_t base)
{
    int i;
    if (s_sema < 0 || base >= ROM_EXPECTED_SIZE || block_find(base) >= 0 || s_q_len == QUEUE)
        return;
    for (i = 0; i < s_q_len; i++)
        if (s_queue[(s_q_head + i) % QUEUE] == base)
            return;
    s_queue[(s_q_head + s_q_len) % QUEUE] = base;
    s_q_len++;
    sceKernelSignalSema(s_sema, 1);
}

static int ahead_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    for (;;) {
        uint32_t base;
        int v, n;
        uint64_t t0;
        sceKernelWaitSema(s_sema, 1, NULL);
        sceKernelLockMutex(s_lock, 1, NULL);
        if (!s_q_len) {
            sceKernelUnlockMutex(s_lock, 1);
            continue;
        }
        base = s_queue[s_q_head];
        s_q_head = (s_q_head + 1) % QUEUE;
        s_q_len--;
        if (block_find(base) >= 0 || (v = block_victim()) < 0) {
            sceKernelUnlockMutex(s_lock, 1);
            continue;
        }
        s_block[v].base = base;
        s_block[v].state = B_LOADING;
        s_block[v].ahead = 1;
        s_block[v].used = ++s_stamp;
        sceKernelUnlockMutex(s_lock, 1);
        t0 = sceKernelGetProcessTimeWide();
        n = sceIoPread(s_fd_ahead, s_block_data + (size_t)v * BLOCK_SIZE, BLOCK_SIZE, base);
        sceKernelLockMutex(s_lock, 1, NULL);
        s_stats.ahead_us += (uint32_t)(sceKernelGetProcessTimeWide() - t0);
        s_stats.ahead_calls++;
        s_block[v].len = n > 0 ? (uint32_t)n : 0;
        s_block[v].state = B_READY;
        sceKernelUnlockMutex(s_lock, 1);
    }
    return 0;
}

/* the read-ahead thread, with a handle of its own */
static void ahead_start(const char *path)
{
    if ((s_fd_ahead = sceIoOpen(path, SCE_O_RDONLY, 0)) >= 0 &&
        (s_sema = sceKernelCreateSema("kh_rom_ahead", 0, 0, QUEUE, NULL)) >= 0) {
        const SceUID th = sceKernelCreateThread("kh_rom_ahead", ahead_thread, 0x10000100, 0x4000,
                                                0, SCE_KERNEL_CPU_MASK_USER_ALL, NULL);
        if (th < 0 || sceKernelStartThread(th, 0, NULL) < 0) {
            sceKernelDeleteSema(s_sema);
            s_sema = -1;
        }
    }
}

/* the block at base, read now if no block has it (s_lock held; released while the file is
 * read, or while the read-ahead thread finishes it). -1 without a cache. */
static int block_get(uint32_t base)
{
    for (;;) {
        int i = block_find(base);
        if (i >= 0 && s_block[i].state == B_LOADING) {
            /* the read-ahead thread is on it */
            const uint64_t t0 = sceKernelGetProcessTimeWide();
            sceKernelUnlockMutex(s_lock, 1);
            sceKernelDelayThread(200);
            sceKernelLockMutex(s_lock, 1, NULL);
            s_stats.wait_us += (uint32_t)(sceKernelGetProcessTimeWide() - t0);
            s_total_wait_us += (uint32_t)(sceKernelGetProcessTimeWide() - t0);
            continue;
        }
        if (i >= 0) {
            Block *b = &s_block[i];
            b->used = ++s_stamp;
            s_stats.hits++;
            if (b->ahead) {
                b->ahead = 0;
                s_stats.ahead_hits++;
                ahead_queue(base + AHEAD * BLOCK_SIZE);
            }
            return i;
        }
        if ((i = block_victim()) < 0) {
            sceKernelUnlockMutex(s_lock, 1);
            sceKernelDelayThread(200);
            sceKernelLockMutex(s_lock, 1, NULL);
            continue;
        }
        {
            Block *b = &s_block[i];
            /* a file read through: the next blocks to the read-ahead thread */
            const int sequential = s_last_end != 0xffffffffu && s_last_end >= base - BLOCK_SIZE &&
                                   s_last_end <= base + BLOCK_SIZE && base;
            uint64_t t0;
            int n, k;
            b->base = base;
            b->state = B_LOADING;
            b->ahead = 0;
            b->used = ++s_stamp;
            if (sequential)
                for (k = 1; k <= AHEAD; k++)
                    ahead_queue(base + (uint32_t)k * BLOCK_SIZE);
            sceKernelUnlockMutex(s_lock, 1);
            t0 = sceKernelGetProcessTimeWide();
            n = sceIoPread(s_fd, s_block_data + (size_t)i * BLOCK_SIZE, BLOCK_SIZE, base);
            sceKernelLockMutex(s_lock, 1, NULL);
            s_stats.io_us += (uint32_t)(sceKernelGetProcessTimeWide() - t0);
            s_stats.io_calls++;
            s_total_io_us += (uint32_t)(sceKernelGetProcessTimeWide() - t0);
            s_total_io_calls++;
            b->len = n > 0 ? (uint32_t)n : 0;
            b->state = B_READY;
            return i;
        }
    }
}

#define PATCHES_MAX 256
static struct {
    uint32_t offset, size;
    uint8_t *data;
    void *last_dst;
} s_patch[PATCHES_MAX];
static int s_npatch;

int rom_patch(uint32_t offset, const void *data, uint32_t size)
{
    uint8_t *copy;
    if (s_npatch >= PATCHES_MAX || !size || !(copy = malloc(size)))
        return -1;
    memcpy(copy, data, size);
    s_patch[s_npatch].offset = offset;
    s_patch[s_npatch].size = size;
    s_patch[s_npatch].data = copy;
    s_patch[s_npatch].last_dst = NULL;
    return s_npatch++;
}

void *rom_patch_last_dst(int id)
{
    return id >= 0 && id < s_npatch ? s_patch[id].last_dst : NULL;
}

/* the patches over [offset, offset + n) applied to what was read there */
static void apply_patches(uint32_t offset, uint8_t *dst, uint32_t n)
{
    int i;
    for (i = 0; i < s_npatch; i++) {
        const uint32_t ps = s_patch[i].offset, pe = ps + s_patch[i].size;
        const uint32_t lo = ps > offset ? ps : offset;
        const uint32_t hi = pe < offset + n ? pe : offset + n;
        if (lo < hi) {
            memcpy(dst + (lo - offset), s_patch[i].data + (lo - ps), hi - lo);
            if (lo == ps && hi == pe)
                s_patch[i].last_dst = dst + (lo - offset);
        }
    }
}

int rom_read(uint32_t offset, void *dst, uint32_t size)
{
    const uint32_t start = offset;
    int n = 0;
    const int mod_n = kh_mod_read(offset, dst, size);
    if (mod_n >= 0)
        return mod_n;
    if (offset >= ROM_EXPECTED_SIZE)
        return 0;
    if (size > ROM_EXPECTED_SIZE - offset)
        size = ROM_EXPECTED_SIZE - offset;
    sceKernelLockMutex(s_lock, 1, NULL);
    s_stats.reads++;
    if (!s_stamp)
        cache_init();
    if (size >= DIRECT_MIN || !s_blocks) {
        uint64_t t0 = sceKernelGetProcessTimeWide();
        n = sceIoPread(s_fd, dst, size, offset);
        s_stats.io_us += (uint32_t)(sceKernelGetProcessTimeWide() - t0);
        s_stats.io_calls++;
        s_total_io_us += (uint32_t)(sceKernelGetProcessTimeWide() - t0);
        s_total_io_calls++;
    } else {
        uint8_t *out = dst;
        while (size) {
            const uint32_t base = offset & ~(BLOCK_SIZE - 1), in = offset - base;
            const int bi = block_get(base);
            const Block *b = &s_block[bi];
            uint32_t take = BLOCK_SIZE - in;
            if (take > size)
                take = size;
            if (in >= b->len)
                break;
            if (take > b->len - in)
                take = b->len - in;
            memcpy(out, s_block_data + (size_t)bi * BLOCK_SIZE + in, take);
            out += take;
            offset += take;
            size -= take;
            n += (int)take;
        }
    }
    s_last_end = start + (uint32_t)(n > 0 ? n : 0);
    if (n > 0 && s_npatch)
        apply_patches(start, dst, (uint32_t)n);
    sceKernelUnlockMutex(s_lock, 1);
    return n;
}

void rom_take_stats(RomStats *out)
{
    sceKernelLockMutex(s_lock, 1, NULL);
    *out = s_stats;
    memset(&s_stats, 0, sizeof(s_stats));
    sceKernelUnlockMutex(s_lock, 1);
}

void rom_totals(uint32_t *io_us, uint32_t *io_calls, uint32_t *wait_us)
{
    *io_us = s_total_io_us;
    *io_calls = s_total_io_calls;
    *wait_us = s_total_wait_us;
}

const uint8_t *rom_header(void)
{
    return s_header;
}

void rom_close(void)
{
    if (s_fd >= 0)
        sceIoClose(s_fd);
    s_fd = -1;
}

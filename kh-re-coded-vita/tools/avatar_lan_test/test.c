/* Host test for the real avatar_lan.c local Tag Mode path. Compiles avatar_lan.c and
 * avatar_local.c; fakes the game's Tag panel context, profile history and network stubs. */
#include "config.h"
#include <psp2/net/netctl.h>

#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

void kh_avatar_lan_begin(const void *card);
void kh_avatar_lan_end(void);
int __wrap_TickConnectState(void);
void __wrap_FreePanelBuffers(void);

#define CARD_SIZE 0x70
#define CTX_SIZE 0xe000
#define MAX_CALLS 2048
#define MAX_ATTEMPTS 512

typedef struct {
    uint8_t key[0x10];
    uint8_t name[0x16];
    uint8_t icon_frame;
} Record;

typedef struct {
    Record rec;
    int index;
} CallRecord;

static uint8_t s_ctx[CTX_SIZE];
uint8_t *gWirelessMenuWork = s_ctx;
KhConfig kh_config;
int kh_log_verbose;

static char s_log[16384];
static int s_log_len;

static uint8_t s_base[CARD_SIZE];
static uint8_t s_last_validated[CARD_SIZE];
static int s_last_validated_valid;

static Record s_history[90];
static int s_count;
static int s_history_appends;
static CallRecord s_bonus[MAX_CALLS], s_counter[MAX_CALLS];
static int s_bonus_calls, s_counter_calls;

static uint8_t s_attempt_keys[MAX_ATTEMPTS][0x10];
static int s_attempts, s_force_reject;

static int s_real_ticks, s_real_frees;
static uint8_t s_last_free_card0[CARD_SIZE];
static int s_last_free_selected = -1, s_last_free_count = -1;

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
           (uint32_t)p[3] << 24;
}

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void ascii16(uint8_t out[22], const char *s)
{
    memset(out, 0, 22);
    for (int i = 0; i < 11 && s[i]; i++) {
        out[i * 2] = (uint8_t)s[i];
        out[i * 2 + 1] = 0;
    }
}

static uint32_t packed_field(const uint8_t *b, int field)
{
    const uint32_t w0 = le32(b), w1 = le32(b + 4), w2 = le32(b + 8), w3 = le32(b + 12);
    switch (field) {
    case 6: return w0 & 0x1f;
    case 17: return (w0 >> 5) & 0x1f;
    case 12: return (w0 >> 10) & 0x3f;
    case 20: return (w0 >> 16) & 0x7f;
    case 21: return (w0 >> 23) & 0x7f;
    case 0: return w1 & 0xf;
    case 1: return (w1 >> 4) & 0xf;
    case 3: return (w1 >> 8) & 0xff;
    case 4: return (w1 >> 16) & 0x1f;
    case 5: return (w1 >> 21) & 0x1f;
    case 2: return (w1 >> 26) & 0x3f;
    case 7: return w2 & 0x7f;
    case 8: return (w2 >> 7) & 0x7f;
    case 9: return (w2 >> 14) & 0x7f;
    case 10: return (w2 >> 21) & 0x7f;
    case 15: return (w2 >> 28) & 0xf;
    case 11: return w3 & 0x7f;
    case 16: return (w3 >> 7) & 0x7f;
    case 13: return (w3 >> 14) & 0x3f;
    case 19: return (w3 >> 20) & 0x1f;
    case 14: return (w3 >> 25) & 0x1f;
    default: return 0;
    }
}

static int wide_len(const uint8_t *p, int max_units)
{
    for (int i = 0; i < max_units; i++)
        if (!p[i * 2] && !p[i * 2 + 1])
            return i;
    return max_units;
}

static int card_valid(const uint8_t *card)
{
    static const uint32_t limits[5] = {
        0x8A210505u, 0x41120B0Fu, 0x3A594543u, 0x0508342Eu, 0x12001160u,
    };
    const uint8_t *lim = (const uint8_t *)limits;
    if (card[0x68] >= 6 || card[0x67] >= 0x20 || card[0x66] > 99 || card[0x65] >= 11)
        return 0;
    if (card[0x64] != 0 && card[0x64] != 1)
        return 0;
    if (wide_len(card + 0x26, 0x1b) >= 0x1b || wide_len(card + 0x10, 0x0b) >= 0x0b)
        return 0;
    for (int i = 0; i < 20; i++) {
        const uint32_t value = packed_field(card, i) - 1u;
        if (i != 18) {
            if (value >= lim[i])
                return 0;
        } else if (value != 0xffffffffu) {
            return 0;
        }
    }
    return 1;
}

static void make_base(uint8_t card[CARD_SIZE])
{
    memset(card, 0, CARD_SIZE);
    put_le32(card + 0, 1u | 1u << 5 | 1u << 10 | 1u << 16 | 1u << 23);
    put_le32(card + 4, 1u | 1u << 4 | 1u << 8 | 1u << 16 | 1u << 21 | 1u << 26);
    put_le32(card + 8, 1u | 1u << 7 | 1u << 14 | 1u << 21 | 1u << 28);
    put_le32(card + 12, 1u | 1u << 7 | 1u << 14 | 1u << 20 | 1u << 25);
    ascii16(card + 0x10, "Sora");
    ascii16(card + 0x26, "Hello");
    card[0x5c] = 0x34;
    card[0x5d] = 0x12;
    card[0x68] = 0;
}

static int name_is(const uint8_t *card, const char *name)
{
    uint8_t expected[22];
    ascii16(expected, name);
    return !memcmp(card + 0x10, expected, sizeof(expected));
}

static void record_card(const uint8_t *card, Record *out)
{
    memcpy(out->key, card, 0x10);
    memcpy(out->name, card + 0x10, 0x16);
    out->icon_frame = card[0x68];
}

static void append_history(const uint8_t *card)
{
    if (s_count >= 90) {
        memmove(&s_history[0], &s_history[1], 89 * sizeof(s_history[0]));
        s_count = 89;
    }
    record_card(card, &s_history[s_count++]);
}

static int ctx_flag(int index)
{
    return index >= 0 && index < 3 ? (s_ctx[0xe1] >> index) & 1 : 0;
}

static void reset_counters(void)
{
    s_history_appends = 0;
    s_bonus_calls = s_counter_calls = 0;
    s_attempts = 0;
    s_force_reject = 0;
    s_real_ticks = s_real_frees = 0;
    memset(s_attempt_keys, 0, sizeof(s_attempt_keys));
    memset(s_bonus, 0, sizeof(s_bonus));
    memset(s_counter, 0, sizeof(s_counter));
    s_last_validated_valid = 0;
}

static void reset_history(void)
{
    s_count = 0;
    memset(s_history, 0, sizeof(s_history));
}

/* ---- Fake game functions called by avatar_lan.c ---- */

void log_flush(void)
{
}

void log_printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(s_log + s_log_len, sizeof(s_log) - (size_t)s_log_len, fmt, ap);
    va_end(ap);
    if (n > 0) {
        s_log_len += n;
        if (s_log_len >= (int)sizeof(s_log))
            s_log_len = (int)sizeof(s_log) - 1;
    }
}

int IsPlayerCardValid(void *card)
{
    memcpy(s_last_validated, card, CARD_SIZE);
    s_last_validated_valid = 1;
    return card_valid(card);
}

int TestContextFlagBit(int index)
{
    return ctx_flag(index);
}

int AddReceivedPlayerCard(void *vcard)
{
    const uint8_t *card = vcard;
    const uint8_t *mac = card + 0x5e;
    if (s_attempts < MAX_ATTEMPTS)
        memcpy(s_attempt_keys[s_attempts], card, 0x10);
    s_attempts++;
    if (s_ctx[0xe0] & 4)
        return 0;
    if (s_ctx[4] >= 3)
        return 0;
    for (int i = 0; i < 30; i++) {
        if (!memcmp(s_ctx + 8 + i * 6, mac, 6))
            return 0;
    }
    if (s_force_reject > 0) {
        s_force_reject--;
        return 0;
    }
    for (int i = 0; i < s_count; i++) {
        if (!memcmp(s_history[i].key, card, 0x10) &&
            !memcmp(s_history[i].name, card + 0x10, 0x16))
            return 0;
    }
    int slot = 0;
    while (slot < 3 && ctx_flag(slot))
        slot++;
    if (slot >= 3)
        return 0;
    s_ctx[0xe1] |= (uint8_t)(1u << slot);
    memcpy(s_ctx + 0xcf58 + slot * CARD_SIZE, card, CARD_SIZE);
    memcpy(s_ctx + 8 + s_ctx[5] * 6, mac, 6);
    if (++s_ctx[5] >= 30)
        s_ctx[5] = 0;
    s_ctx[4]++;
    s_ctx[0xe0] |= 0x80;
    return 1;
}

void ApplyWirelessCardProgressBonus(void)
{
    assert(s_bonus_calls < MAX_CALLS);
    const int index = *(int *)(s_ctx + 0xec);
    assert(index >= 0 && index < 3);
    s_bonus[s_bonus_calls].index = index;
    record_card(s_ctx + 0xcf58 + index * CARD_SIZE, &s_bonus[s_bonus_calls].rec);
    s_bonus_calls++;
}

void UpdatePlayerCounter(void)
{
    assert(s_counter_calls < MAX_CALLS);
    const int index = *(int *)(s_ctx + 0xec);
    assert(index >= 0 && index < 3);
    s_counter[s_counter_calls].index = index;
    record_card(s_ctx + 0xcf58 + index * CARD_SIZE, &s_counter[s_counter_calls].rec);
    s_counter_calls++;
}

/* In the port command 0x80000001 receives the 32-bit card pointer in the value argument.
 * On this 64-bit host test only its low bits arrive, so use the card just validated by
 * complete_local_history (IsPlayerCardValid runs immediately before Dispatch). */
uint32_t DispatchContextCommand(uint32_t command, uint32_t value, uint32_t extra, void *buffer)
{
    (void)value;
    (void)extra;
    (void)buffer;
    if (command == 0x80000001u) {
        assert(s_last_validated_valid);
        append_history(s_last_validated);
        s_history_appends++;
    }
    return 0;
}

int __real_TickConnectState(void)
{
    return ++s_real_ticks;
}

void __real_FreePanelBuffers(void)
{
    s_real_frees++;
    memcpy(s_last_free_card0, s_ctx + 0xcf58, CARD_SIZE);
    memcpy(&s_last_free_selected, s_ctx + 0xec, sizeof(s_last_free_selected));
    s_last_free_count = s_ctx[4];
    /* A new Tag Mode panel context starts empty; the profile history stays in RAM. */
    memset(s_ctx, 0, sizeof(s_ctx));
}

/* ---- Network stubs: make local Wi-Fi start fail, as on a Vita without Wi-Fi ---- */

int sceSysmoduleIsLoaded(int id) { (void)id; return -1; }
int sceSysmoduleLoadModule(int id) { (void)id; return -1; }
int sceKernelGetRandomNumber(void *buffer, unsigned size) { memset(buffer, 0, size); return 0; }
uint64_t sceKernelGetProcessTimeWide(void) { return 0; }
uint16_t sceNetHtons(uint16_t port) { return port; }
long long sceNetShowNetstat(void) { return -1; }
int sceNetInit(SceNetInitParam *param) { (void)param; return -1; }
void sceNetTerm(void) {}
int sceNetCtlInit(void) { return -1; }
void sceNetCtlTerm(void) {}
int sceNetCtlInetGetState(int *state) { *state = 0; return -1; }
int sceNetCtlInetGetInfo(int code, SceNetCtlInfo *info) { (void)code; (void)info; return -1; }
int sceNetSocket(const char *name, int domain, int type, int protocol)
{ (void)name; (void)domain; (void)type; (void)protocol; return -1; }
int sceNetSetsockopt(int socket, int level, int option, const void *value, unsigned size)
{ (void)socket; (void)level; (void)option; (void)value; (void)size; return -1; }
int sceNetBind(int socket, const SceNetSockaddr *address, unsigned size)
{ (void)socket; (void)address; (void)size; return -1; }
int sceNetSendto(int socket, const void *data, unsigned size, int flags,
                 const SceNetSockaddr *address, unsigned address_size)
{ (void)socket; (void)data; (void)size; (void)flags; (void)address; (void)address_size; return -1; }
int sceNetRecvfrom(int socket, void *data, unsigned size, int flags,
                   SceNetSockaddr *address, unsigned *address_size)
{ (void)socket; (void)data; (void)size; (void)flags; (void)address; (void)address_size; return -1; }
int sceNetSocketClose(int socket) { (void)socket; return 0; }
int sceNetInetPton(int family, const char *text, SceNetInAddr *address)
{ (void)family; (void)text; (void)address; return 0; }

/* ---- Test helpers ---- */

/* Mirrors the 0x6e confirm loop in UpdatePanelShareState for one occupied remote/local slot. */
static void confirm_slot_test(int slot)
{
    memcpy(s_ctx + 0xec, &slot, sizeof(slot));
    ApplyWirelessCardProgressBonus();
    UpdatePlayerCounter();
    append_history(s_ctx + 0xcf58 + slot * CARD_SIZE);
    s_history_appends++;
}

static void finish_confirm(int slot_count, Record out[90])
{
    assert(slot_count == 3);
    for (int slot = 0; slot < 3; slot++)
        if (ctx_flag(slot))
            confirm_slot_test(slot);
    assert(s_history_appends == slot_count);
    assert(s_bonus_calls == slot_count && s_counter_calls == slot_count);

    uint8_t saved_card0[CARD_SIZE];
    memcpy(saved_card0, s_ctx + 0xcf58, CARD_SIZE);
    const int saved_selected = 2;
    memcpy(s_ctx + 0xec, &saved_selected, sizeof(saved_selected));
    memset(s_last_free_card0, 0, sizeof(s_last_free_card0));
    s_last_free_selected = -1;
    s_last_free_count = -1;
    const int frees_before = s_real_frees;

    __wrap_FreePanelBuffers();

    assert(s_real_frees == frees_before + 1);
    assert(s_last_free_selected == saved_selected); /* selectedCard restored */
    assert(!memcmp(s_last_free_card0, saved_card0, CARD_SIZE)); /* cards[0] restored */
    assert(s_last_free_count == slot_count);
    assert(s_ctx[4] == 0);

    assert(s_history_appends == slot_count + 90);
    assert(s_bonus_calls == slot_count + 90);
    assert(s_counter_calls == slot_count + 90);
    assert(s_count == 90);
    for (int i = 0; i < 90; i++) {
        char expected[16];
        uint8_t expected16[22];
        snprintf(expected, sizeof(expected), "Vita %03d", i + 1);
        ascii16(expected16, expected);
        assert(!memcmp(s_history[i].name, expected16, 22));
        assert(s_history[i].name[16] == 0 && s_history[i].name[17] == 0);
        for (int j = 0; j < i; j++)
            assert(memcmp(s_history[i].key, s_history[j].key, 0x10) != 0);
        const int bi = s_bonus_calls - 90 + i;
        const int ci = s_counter_calls - 90 + i;
        assert(s_bonus[bi].index == 0 && s_counter[ci].index == 0);
        assert(!memcmp(s_bonus[bi].rec.key, s_history[i].key, 0x10));
        assert(!memcmp(s_bonus[bi].rec.name, s_history[i].name, 0x16));
        assert(!memcmp(s_counter[ci].rec.key, s_history[i].key, 0x10));
        assert(!memcmp(s_counter[ci].rec.name, s_history[i].name, 0x16));
        assert(s_bonus[bi].rec.icon_frame == (uint8_t)(i % 6));
        if (out)
            out[i] = s_history[i];
    }
}

static void make_remote(uint8_t card[CARD_SIZE], int slot)
{
    memcpy(card, s_base, CARD_SIZE);
    put_le32(card, 0x40000000u | (uint32_t)slot);
    char name[16];
    snprintf(name, sizeof(name), "Remote %d", slot + 1);
    ascii16(card + 0x10, name);
    card[0x5e] = 0x02;
    card[0x5f] = 0x56;
    card[0x60] = 0x49;
    card[0x61] = 0x54;
    card[0x62] = 0xaa;
    card[0x63] = (uint8_t)(slot + 1);
}

int main(void)
{
    Record session1[90], session2[90];
    make_base(s_base);
    assert(card_valid(s_base));
    memset(s_ctx, 0, sizeof(s_ctx));
    gWirelessMenuWork = s_ctx;
    kh_config.avatar_local_tags = 1;

    /* Session 1: busy flag retries the same card; local Wi-Fi failure does not stop local cards. */
    reset_history();
    reset_counters();
    kh_avatar_lan_begin(s_base);
    assert(strstr(s_log, "local Tag cards on (session") != NULL);
    assert(strstr(s_log, "local Wi-Fi could not start") != NULL);
    s_ctx[0xe0] |= 4; /* busy */
    __wrap_TickConnectState();
    assert(s_ctx[4] == 0 && s_attempts == 1);
    s_ctx[0xe0] &= (uint8_t)~4;
    for (int guard = 0; s_ctx[4] < 3 && guard < 10; guard++)
        __wrap_TickConnectState();
    assert(s_ctx[4] == 3 && s_attempts == 4);
    assert(!memcmp(s_attempt_keys[0], s_attempt_keys[1], 0x10)); /* same card retried */
    for (int i = 1; i < 4; i++)
        for (int j = 1; j < i; j++)
            assert(memcmp(s_attempt_keys[i], s_attempt_keys[j], 0x10) != 0);
    assert(name_is(s_ctx + 0xcf58, "Vita 001"));
    assert(name_is(s_ctx + 0xcf58 + CARD_SIZE, "Vita 002"));
    assert(name_is(s_ctx + 0xcf58 + 2 * CARD_SIZE, "Vita 003"));
    __wrap_TickConnectState(); /* full panel: no new attempt */
    assert(s_attempts == 4 && s_ctx[4] == 3);
    assert(s_real_ticks == 5);
    finish_confirm(3, session1);

    /* Session 2 in the same boot: old 90-card history is present, new session cards are
     * different keys and are accepted; the fill replaces the old history. */
    reset_counters(); /* keep history and Wi-Fi-off log */
    kh_avatar_lan_begin(s_base);
    for (int guard = 0; s_ctx[4] < 3 && guard < 10; guard++)
        __wrap_TickConnectState();
    assert(s_ctx[4] == 3 && s_attempts == 3);
    finish_confirm(3, session2);
    for (int i = 0; i < 90; i++)
        for (int j = 0; j < 90; j++)
            assert(memcmp(session1[i].key, session2[j].key, 0x10) != 0);

    /* All three slots filled by remote players: no local slot add, but confirm still fills
     * 90 unique local cards and runs per-card progress updates. */
    reset_history();
    reset_counters();
    kh_avatar_lan_begin(s_base);
    for (int slot = 0; slot < 3; slot++) {
        uint8_t remote[CARD_SIZE];
        make_remote(remote, slot);
        AddReceivedPlayerCard(remote);
        assert(s_ctx[4] == slot + 1);
    }
    s_attempts = 0;
    __wrap_TickConnectState();
    assert(s_attempts == 0 && s_ctx[4] == 3);
    finish_confirm(3, NULL);

    /* A rejected (non-duplicate, non-busy) candidate is skipped, not retried forever. */
    reset_history();
    reset_counters();
    s_force_reject = 1;
    kh_avatar_lan_begin(s_base);
    __wrap_TickConnectState();
    assert(s_ctx[4] == 0 && s_attempts == 1 && s_force_reject == 0);
    __wrap_TickConnectState();
    assert(s_ctx[4] == 1 && s_attempts == 2);
    assert(memcmp(s_attempt_keys[0], s_attempt_keys[1], 0x10) != 0);
    assert(!memcmp(s_ctx + 0xcf58, s_attempt_keys[1], 0x10));
    assert(name_is(s_ctx + 0xcf58, "Vita 002"));
    for (int guard = 0; s_ctx[4] < 3 && guard < 10; guard++)
        __wrap_TickConnectState();
    assert(s_ctx[4] == 3 && s_attempts == 4);
    assert(name_is(s_ctx + 0xcf58, "Vita 002"));
    assert(name_is(s_ctx + 0xcf58 + CARD_SIZE, "Vita 003"));
    assert(name_is(s_ctx + 0xcf58 + 2 * CARD_SIZE, "Vita 004"));
    finish_confirm(3, NULL);

    /* Confirm without a panel context: history still gets the 90 cards. */
    reset_history();
    reset_counters();
    kh_avatar_lan_begin(s_base);
    gWirelessMenuWork = NULL;
    const int frees_before = s_real_frees;
    __wrap_FreePanelBuffers();
    assert(s_real_frees == frees_before + 1);
    assert(s_count == 90 && s_history_appends == 90);
    assert(s_bonus_calls == 0 && s_counter_calls == 0);
    for (int i = 0; i < 90; i++) {
        char expected[16];
        uint8_t expected16[22];
        snprintf(expected, sizeof(expected), "Vita %03d", i + 1);
        ascii16(expected16, expected);
        assert(!memcmp(s_history[i].name, expected16, 22));
        for (int j = 0; j < i; j++)
            assert(memcmp(s_history[i].key, s_history[j].key, 0x10) != 0);
    }
    gWirelessMenuWork = s_ctx;

    /* Setting off: nothing is injected and confirm leaves the history alone. */
    kh_config.avatar_local_tags = 0;
    reset_history();
    reset_counters();
    kh_avatar_lan_begin(s_base);
    __wrap_TickConnectState();
    assert(s_ctx[4] == 0 && s_attempts == 0);
    __wrap_FreePanelBuffers();
    assert(s_count == 0 && s_history_appends == 0);
    assert(s_bonus_calls == 0 && s_counter_calls == 0);

    /* No base card: local cards stay off. */
    kh_config.avatar_local_tags = 1;
    reset_history();
    reset_counters();
    kh_avatar_lan_begin(NULL);
    __wrap_TickConnectState();
    assert(s_ctx[4] == 0 && s_attempts == 0);
    __wrap_FreePanelBuffers();
    assert(s_count == 0 && s_history_appends == 0);

    puts("avatar_lan_test: real Tag Mode path, second session, busy/reject skip, confirm fill OK");
    return 0;
}

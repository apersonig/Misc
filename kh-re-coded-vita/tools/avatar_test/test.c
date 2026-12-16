#include "avatar_local.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CARD_SIZE 0x70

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

static void put_ascii16(uint8_t *dst, unsigned units, const char *text)
{
    unsigned i = 0;
    for (; i < units && text[i]; i++) {
        dst[i * 2] = (uint8_t)text[i];
        dst[i * 2 + 1] = 0;
    }
    for (; i < units; i++) {
        dst[i * 2] = 0;
        dst[i * 2 + 1] = 0;
    }
}

/* Mirrors GetPackedFieldValue_02069504 from the decompilation. */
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
    for (int i = 0; i < max_units; i++) {
        if (!p[i * 2] && !p[i * 2 + 1])
            return i;
    }
    return max_units;
}

/* Mirrors IsPlayerCardValid_020736e0, data_ov002_0206ada0 and GetPackedFieldValue. */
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
    if (wide_len(card + 0x26, 0x1b) >= 0x1b)
        return 0;
    if (wide_len(card + 0x10, 0x0b) >= 0x0b)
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
    /* Every packed field starts at raw value 1 (valid for all category limits). */
    const uint32_t w0 = 1u | (1u << 5) | (1u << 10) | (1u << 16) | (1u << 23);
    const uint32_t w1 = 1u | (1u << 4) | (1u << 8) | (1u << 16) | (1u << 21) | (1u << 26);
    const uint32_t w2 = 1u | (1u << 7) | (1u << 14) | (1u << 21) | (1u << 28);
    const uint32_t w3 = 1u | (1u << 7) | (1u << 14) | (1u << 20) | (1u << 25);
    put_le32(card + 0, w0);
    put_le32(card + 4, w1);
    put_le32(card + 8, w2);
    put_le32(card + 12, w3);
    put_ascii16(card + 0x10, 0x0b, "Sora");
    put_ascii16(card + 0x26, 0x1b, "Hello");
    card[0x5c] = 0x34;
    card[0x5d] = 0x12;
    card[0x5e] = 0x02; card[0x5f] = 0xaa; card[0x60] = 0xbb;
    card[0x61] = 0xcc; card[0x62] = 0xdd; card[0x63] = 0xee;
    card[0x64] = 0;    /* budgetFlag */
    card[0x65] = 1;    /* modeFlag */
    card[0x66] = 50;   /* level */
    card[0x67] = 1;    /* field67 */
    card[0x68] = 0;    /* field68, icon frame */
}

typedef struct {
    uint8_t key[0x10];
    uint8_t name[0x0b * 2];
    uint8_t icon_frame;
} Record;

static Record s_history[KH_AVATAR_LOCAL_CARDS];
static int s_count;

/* Mirrors AppendProfileHistory: at 90 records, remove slot 0, then append. */
static void append_history(const uint8_t *card)
{
    if (s_count >= KH_AVATAR_LOCAL_CARDS) {
        memmove(&s_history[0], &s_history[1],
                (size_t)(KH_AVATAR_LOCAL_CARDS - 1) * sizeof(s_history[0]));
        s_count = KH_AVATAR_LOCAL_CARDS - 1;
    }
    memcpy(s_history[s_count].key, card, 0x10);
    memcpy(s_history[s_count].name, card + 0x10, sizeof(s_history[0].name));
    s_history[s_count].icon_frame = card[0x68];
    s_count++;
}

static int find_record(const Record *records, int count, const uint8_t *card)
{
    for (int i = 0; i < count; i++) {
        if (!memcmp(records[i].key, card, 0x10) &&
            !memcmp(records[i].name, card + 0x10, 0x0b * 2))
            return i;
    }
    return -1;
}

static void reset_history(void)
{
    s_count = 0;
    memset(s_history, 0, sizeof(s_history));
}

static void append_remote(uint8_t *card, uint8_t tag)
{
    memset(card, 0, CARD_SIZE);
    put_le32(card, 0x40000000u | tag);
    put_ascii16(card + 0x10, 0x0b, "Remote");
    card[0x10] = (uint8_t)('R' + tag);
    card[0x5e] = 0x02;
    card[0x63] = tag;
}

static void fill_all(const uint8_t cards[KH_AVATAR_LOCAL_CARDS][CARD_SIZE])
{
    for (int i = 0; i < KH_AVATAR_LOCAL_CARDS; i++)
        append_history(cards[i]);
}

static void expect_exact_history(const uint8_t cards[KH_AVATAR_LOCAL_CARDS][CARD_SIZE])
{
    assert(s_count == KH_AVATAR_LOCAL_CARDS);
    for (int i = 0; i < KH_AVATAR_LOCAL_CARDS; i++) {
        assert(find_record(s_history, s_count, cards[i]) == i);
        assert(s_history[i].icon_frame == cards[i][0x68]);
    }
}

int main(void)
{
    uint8_t base[CARD_SIZE];
    uint8_t first[KH_AVATAR_LOCAL_CARDS][CARD_SIZE];
    uint8_t second[KH_AVATAR_LOCAL_CARDS][CARD_SIZE];
    make_base(base);
    assert(card_valid(base));

    for (unsigned i = 0; i < KH_AVATAR_LOCAL_CARDS; i++) {
        char expected[16];
        snprintf(expected, sizeof(expected), "Vita %03u", i + 1u);
        kh_avatar_local_make(first[i], base, i);
        assert(card_valid(first[i]));
        assert(wide_len(first[i] + 0x10, 0x0b) == (int)strlen(expected));
        for (unsigned j = 0; expected[j]; j++) {
            assert(first[i][0x10 + j * 2] == (uint8_t)expected[j] &&
                   first[i][0x10 + j * 2 + 1] == 0);
        }
        assert(wide_len(first[i] + 0x26, 0x1b) == 14);
        assert(!memcmp(first[i] + 0x26, "L\0o\0c\0a\0l\0 \0T\0a\0g\0 \0M\0o\0d\0e\0", 28));
        assert(!memcmp(first[i] + 0x5c, base + 0x5c, 2));      /* icon kept */
        assert(!memcmp(first[i] + 0x64, base + 0x64, 4));      /* budget/mode/level/field67 */
        assert(!memcmp(first[i] + 0x69, base + 0x69, 7));      /* remaining attrs kept */
        assert(first[i][0x68] == i % 6);                      /* icon frame varies */
        assert(first[i][0x5e] == 0x02 && first[i][0x5f] == 0x56 && first[i][0x60] == 0x49 &&
               first[i][0x61] == 0x54 && first[i][0x62] == 0 && first[i][0x63] == i);
        for (unsigned j = 0; j < i; j++) {
            assert(memcmp(first[i], first[j], 0x10) != 0);
            assert(memcmp(first[i] + 0x10, first[j] + 0x10, 0x0b * 2) != 0);
            assert(memcmp(first[i] + 0x5e, first[j] + 0x5e, 6) != 0);
        }
    }

    /* A later Tag session (serial 90..179) must have new keys and fresh names. */
    for (unsigned i = 0; i < KH_AVATAR_LOCAL_CARDS; i++) {
        const unsigned serial = KH_AVATAR_LOCAL_CARDS + i;
        char expected[16];
        snprintf(expected, sizeof(expected), "Vita %03u", i + 1u);
        kh_avatar_local_make(second[i], base, serial);
        assert(card_valid(second[i]));
        assert(wide_len(second[i] + 0x10, 0x0b) == (int)strlen(expected));
        for (unsigned j = 0; expected[j]; j++) {
            assert(second[i][0x10 + j * 2] == (uint8_t)expected[j] &&
                   second[i][0x10 + j * 2 + 1] == 0);
        }
        assert(second[i][0x68] == (uint8_t)(serial % 6u));
        for (unsigned j = 0; j < KH_AVATAR_LOCAL_CARDS; j++) {
            assert(memcmp(second[i], first[j], 0x10) != 0);
            assert(memcmp(second[i] + 0x5e, first[j] + 0x5e, 6) != 0);
        }
        for (unsigned j = 0; j < i; j++)
            assert(memcmp(second[i], second[j], 0x10) != 0);
    }

    /* Last serial of the key space stays valid and has the last session name. */
    uint8_t last[CARD_SIZE], wrap[CARD_SIZE], last_name[0x0b * 2];
    put_ascii16(last_name, 0x0b, "Vita 090");
    kh_avatar_local_make(last, base, KH_AVATAR_LOCAL_SERIAL_SPACE - 1u);
    kh_avatar_local_make(wrap, base, KH_AVATAR_LOCAL_SERIAL_SPACE);
    assert(card_valid(last));
    assert(wide_len(last + 0x10, 0x0b) == 8);
    assert(!memcmp(last + 0x10, last_name, 16));
    assert(!memcmp(wrap, first[0], 0x10)); /* key wraps after the key space */
    assert(!memcmp(wrap + 0x10, first[0] + 0x10, 0x0b * 2));
    assert(wrap[0x68] == first[0][0x68]);

    /* Confirm with N local slots then the 90-card fill: history ends with exactly the
     * 90 local cards, with no duplicate keys from the slot appends. */
    for (int slots = 1; slots <= 3; slots++) {
        reset_history();
        for (int i = 0; i < slots; i++)
            append_history(first[i]);
        fill_all(first);
        expect_exact_history(first);
    }

    /* No local slot accepted (slots filled remotely or rejected): confirm still fills 90. */
    reset_history();
    fill_all(first);
    expect_exact_history(first);

    /* A pre-filled history is fully replaced by the 90 new local cards. */
    reset_history();
    for (int i = 0; i < KH_AVATAR_LOCAL_CARDS; i++) {
        uint8_t old[CARD_SIZE];
        append_remote(old, (uint8_t)i);
        append_history(old);
    }
    for (int i = 0; i < 3; i++)
        append_history(first[i]);
    fill_all(first);
    expect_exact_history(first);

    /* Mixed Tag Mode with remote cards: the final history is still the 90 unique local cards. */
    for (int order = 0; order < 3; order++) {
        uint8_t remote[CARD_SIZE], remote2[CARD_SIZE];
        reset_history();
        append_remote(remote, 1);
        append_remote(remote2, 2);
        if (order == 0) {
            append_history(remote);
            append_history(first[0]);
            append_history(first[1]);
        } else if (order == 1) {
            append_history(first[0]);
            append_history(remote);
            append_history(first[1]);
            append_history(remote2);
        } else {
            append_history(first[0]);
            append_history(first[1]);
            append_history(remote);
        }
        fill_all(first);
        expect_exact_history(first);
    }

    /* A second Tag Mode session with the old 90-card history present: new slot cards are
     * accepted (new keys) and the fill replaces the old history with the new 90 cards. */
    reset_history();
    fill_all(first);
    expect_exact_history(first);
    for (int i = 0; i < 3; i++) {
        assert(find_record(s_history, s_count, second[i]) < 0);
        append_history(second[i]);
    }
    fill_all(second);
    expect_exact_history(second);
    for (int i = 0; i < KH_AVATAR_LOCAL_CARDS; i++) {
        for (int j = 0; j < KH_AVATAR_LOCAL_CARDS; j++)
            assert(memcmp(second[i], first[j], 0x10) != 0);
    }

    puts("avatar_test: session-unique valid cards, icon frames and history fill OK");
    return 0;
}

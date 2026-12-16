#include "avatar_local.h"

#include <stdio.h>
#include <string.h>

enum {
    CARD_HEADER = 0x00,
    CARD_NAME = 0x10,
    CARD_MESSAGE = 0x26,
    CARD_MAC = 0x5e,
    CARD_FIELD68 = 0x68,
    NAME_UNITS = 0x0b,
    MESSAGE_UNITS = 0x1b,
};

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

static uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
           (uint32_t)p[3] << 24;
}

static void put_le32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

void kh_avatar_local_make(uint8_t card[KH_AVATAR_LOCAL_CARD_SIZE],
                          const uint8_t base[KH_AVATAR_LOCAL_CARD_SIZE], unsigned serial)
{
    char name[16];
    unsigned number = serial % KH_AVATAR_LOCAL_CARDS;
    unsigned value = serial % KH_AVATAR_LOCAL_SERIAL_SPACE;

    memcpy(card, base, KH_AVATAR_LOCAL_CARD_SIZE);
    snprintf(name, sizeof(name), "Vita %03u", number + 1u);
    put_ascii16(card + CARD_NAME, NAME_UNITS, name);
    put_ascii16(card + CARD_MESSAGE, MESSAGE_UNITS, "Local Tag Mode");

    /* PackedFields word 0 fields. Raw values: field6 1..18, field17 1..16 and field12
     * 1..45 stay inside the limits checked by IsPlayerCardValid (raw max 18, 17, 46);
     * field20 1..18 and field21 1..5 stay well inside their 7-bit fields. The mixed
     * radices 16, 45, 18, 18 and 5 multiply to KH_AVATAR_LOCAL_SERIAL_SPACE, so every
     * serial has a unique key. */
    const uint32_t field17 = value % 16u + 1u;
    value /= 16u;
    const uint32_t field12 = value % 45u + 1u;
    value /= 45u;
    const uint32_t field20 = value % 18u + 1u;
    value /= 18u;
    const uint32_t field6 = value % 18u + 1u;
    value /= 18u;
    const uint32_t field21 = value % 5u + 1u;

    uint32_t word = get_le32(card + CARD_HEADER);
    word &= ~(0x1fu | (0x1fu << 5) | (0x3fu << 10) | (0x7fu << 16) | (0x7fu << 23));
    word |= field6;
    word |= field17 << 5;
    word |= field12 << 10;
    word |= field20 << 16;
    word |= field21 << 23;
    put_le32(card + CARD_HEADER, word);

    /* Locally administered, non-multicast address: unique per card in the session. */
    card[CARD_MAC + 0] = 0x02;
    card[CARD_MAC + 1] = 0x56; /* 'V' */
    card[CARD_MAC + 2] = 0x49; /* 'I' */
    card[CARD_MAC + 3] = 0x54; /* 'T' */
    card[CARD_MAC + 4] = (uint8_t)((serial >> 8) & 0xffu);
    card[CARD_MAC + 5] = (uint8_t)(serial & 0xffu);

    /* PlayerCard.field68 (0..5) becomes the floor's card icon frame. */
    card[CARD_FIELD68] = (uint8_t)(serial % 6u);
}

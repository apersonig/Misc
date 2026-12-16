/* Offline local Tag Mode cards for the Avatar Sector. */
#ifndef KH_AVATAR_LOCAL_H
#define KH_AVATAR_LOCAL_H

#include <stdint.h>

/* 90 received cards are the cap of the game's profile history; they unlock all 100 Avatar
 * Sector floors together with the first floor and the nine special floors. */
enum {
    KH_AVATAR_LOCAL_CARDS = 90,
    KH_AVATAR_LOCAL_CARD_SIZE = 0x70,
    /* Card keys repeat only after this many 90-card sessions (12960 sessions). A session
     * starts on a multiple of 90 so its 90 cards have 90 different keys. */
    KH_AVATAR_LOCAL_SESSIONS = 12960,
    KH_AVATAR_LOCAL_SERIAL_SPACE = KH_AVATAR_LOCAL_SESSIONS * KH_AVATAR_LOCAL_CARDS,
};

/* Write one card from a valid own PlayerCard image. `serial` selects a unique key in
 * 0..KH_AVATAR_LOCAL_SERIAL_SPACE-1. The base card's other attributes are kept; five
 * packed fields in the header, the name, message, MAC and icon frame vary. */
void kh_avatar_local_make(uint8_t card[KH_AVATAR_LOCAL_CARD_SIZE],
                          const uint8_t base[KH_AVATAR_LOCAL_CARD_SIZE], unsigned serial);

#endif

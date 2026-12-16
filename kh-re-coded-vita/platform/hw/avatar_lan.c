#include "log.h"
#include "avatar_local.h"
#include "config.h"

#include <psp2/kernel/rng.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

enum {
    AVATAR_PORT = 32770,
    CARD_SIZE = 0x70,
    CARD_MAC = 0x5e,
    PEER_LIMIT = 30,
    NET_POOL_SIZE = 1024 * 1024,
    LOCAL_SLOTS = 3,
    CTX_SELECTED_CARD = 0xec,
    CTX_CARDS = 0xcf58,
};

typedef struct {
    uint8_t signature[8];
    _Alignas(uint32_t) uint8_t card[CARD_SIZE];
} AvatarPacket;

static const uint8_t s_signature[] = { 'K', 'H', 'R', 'C', 'T', 'A', 'G', 1 };
static _Alignas(64) uint8_t s_net_memory[NET_POOL_SIZE];
static AvatarPacket s_offer;
static uint8_t s_seen[PEER_LIMIT][6];
static unsigned s_seen_count;
static int s_socket = -1, s_active, s_net_owned, s_ctl_owned;
static uint64_t s_next_offer;
static uint32_t s_ip, s_mask;
static uint8_t s_local_base[CARD_SIZE];
static int s_local_enabled, s_local_sent, s_local_next, s_local_invalid, s_local_filled;
static unsigned s_local_serial, s_local_session;
static int s_local_session_ready;

/* Temporary Tag Mode Go-path trace: one synced line per step, so the last step
 * reached survives a native crash even without kubridge. */
void kh_go_trace(const char *what, int value)
{
    LOG("go: %s (%d)", what, value);
    log_flush();
}

extern int IsPlayerCardValid(void *card);
extern int AddReceivedPlayerCard(void *card);
extern void ApplyWirelessCardProgressBonus(void);
extern void UpdatePlayerCounter(void);
extern int TestContextFlagBit(int index);
extern uint32_t DispatchContextCommand(uint32_t command, uint32_t value,
                                       uint32_t extra, void *buffer);
extern uint8_t *gWirelessMenuWork;
extern int __real_TickConnectState(void);
extern void __real_FreePanelBuffers(void);

static void end_network(void)
{
    s_active = 0;
    if (s_socket >= 0) {
        sceNetSocketClose(s_socket);
        s_socket = -1;
    }
    if (s_ctl_owned)
        sceNetCtlTerm();
    if (s_net_owned)
        sceNetTerm();
    s_ctl_owned = s_net_owned = 0;
}

void kh_avatar_lan_end(void)
{
    end_network();
    s_local_enabled = 0;
    s_local_sent = 0;
    s_local_next = 0;
    s_local_invalid = 0;
    s_local_filled = 0;
}

void kh_avatar_lan_begin(const void *card)
{
    kh_go_trace("avatar begin", card != NULL);
    kh_avatar_lan_end();
    if (card)
        memcpy(s_local_base, card, CARD_SIZE);
    s_local_enabled = card != NULL && kh_config.avatar_local_tags;
    if (s_local_enabled) {
        if (!s_local_session_ready) {
            const time_t now = time(NULL);
            s_local_session = now == (time_t)-1 ? 0u :
                (unsigned)now % KH_AVATAR_LOCAL_SESSIONS;
            s_local_session_ready = 1;
        } else {
            s_local_session = (s_local_session + 1u) % KH_AVATAR_LOCAL_SESSIONS;
        }
        s_local_serial = s_local_session * KH_AVATAR_LOCAL_CARDS;
        LOG("avatar: local Tag cards on (session %u, 90 cards on confirm)", s_local_session);
    }
    kh_go_trace("avatar local flag", s_local_enabled);
    SceNetInitParam init = { s_net_memory, sizeof(s_net_memory), 0 };
    SceNetSockaddrIn address = {
        .sin_len = sizeof(address),
        .sin_family = SCE_NET_AF_INET,
        .sin_port = sceNetHtons(AVATAR_PORT),
    };
    int error = sceSysmoduleIsLoaded(SCE_SYSMODULE_NET);
    if (error != SCE_SYSMODULE_LOADED) {
        error = sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
        if (error < 0)
            goto unavailable;
    }
    kh_go_trace("avatar net module", (int)error);
    if ((int32_t)sceNetShowNetstat() == (int32_t)SCE_NET_ERROR_ENOTINIT) {
        error = sceNetInit(&init);
        if (error < 0)
            goto unavailable;
        s_net_owned = 1;
    }
    kh_go_trace("avatar net init", 0);
    error = sceNetCtlInit();
    if (error < 0 && (uint32_t)error != 0x80412102u) /* SCE_NET_CTL_ERROR_NOT_TERMINATED */
        goto unavailable;
    s_ctl_owned = error == 0;
    kh_go_trace("avatar netctl init", (int)error);
    error = sceNetSocket("Re:coded Tag", SCE_NET_AF_INET, SCE_NET_SOCK_DGRAM, SCE_NET_IPPROTO_UDP);
    if (error < 0)
        goto unavailable;
    s_socket = error;
    kh_go_trace("avatar socket", (int)error);
    const int enabled = 1;
    error = sceNetSetsockopt(s_socket, SCE_NET_SOL_SOCKET, SCE_NET_SO_BROADCAST, &enabled, sizeof(enabled));
    if (error < 0)
        goto unavailable;
    kh_go_trace("avatar setsockopt", (int)error);
    error = sceNetBind(s_socket, (const SceNetSockaddr *)&address, sizeof(address));
    if (error < 0)
        goto unavailable;
    kh_go_trace("avatar bind", (int)error);

    memcpy(s_offer.signature, s_signature, sizeof(s_signature));
    memcpy(s_offer.card, card, CARD_SIZE);
    /* Use a session identifier where the DS protocol stores a MAC address. */
    uint8_t *id = s_offer.card + CARD_MAC;
    error = sceKernelGetRandomNumber(id, 6);
    if (error < 0)
        goto unavailable;
    id[0] = (uint8_t)((id[0] & 0xfc) | 2);
    s_ip = s_mask = 0;
    s_seen_count = 0;
    s_next_offer = 0;
    s_active = 1;
    LOG("avatar: Tag Mode listening on local Wi-Fi");
    kh_go_trace("avatar ready", 0);
    return;

unavailable:
    LOG("avatar: local Wi-Fi could not start (%08x)", (unsigned)error);
    kh_go_trace("avatar unavailable", (int)error);
    end_network();
}

static void send_offer(void)
{
    SceNetCtlInfo ip_info, mask_info;
    SceNetInAddr ip = {0}, mask = {0};
    int state;
    s_ip = s_mask = 0;
    if (sceNetCtlInetGetState(&state) < 0 || state != SCE_NETCTL_STATE_CONNECTED ||
        sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &ip_info) < 0 ||
        sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_NETMASK, &mask_info) < 0 ||
        sceNetInetPton(SCE_NET_AF_INET, ip_info.ip_address, &ip) != 1 ||
        sceNetInetPton(SCE_NET_AF_INET, mask_info.netmask, &mask) != 1 ||
        !ip.s_addr || !mask.s_addr || mask.s_addr == UINT32_MAX)
        return;
    s_ip = ip.s_addr;
    s_mask = mask.s_addr;
    const SceNetSockaddrIn broadcast = {
        .sin_len = sizeof(broadcast),
        .sin_family = SCE_NET_AF_INET,
        .sin_port = sceNetHtons(AVATAR_PORT),
        .sin_addr = { .s_addr = s_ip | ~s_mask },
    };
    sceNetSendto(s_socket, &s_offer, sizeof(s_offer), SCE_NET_MSG_DONTWAIT,
                 (const SceNetSockaddr *)&broadcast, sizeof(broadcast));
}

static int terminated(const uint8_t *text, unsigned size)
{
    for (unsigned i = 0; i < size; i += 2)
        if (!text[i] && !text[i + 1])
            return 1;
    return 0;
}

static void receive_card(AvatarPacket *packet)
{
    uint8_t *card = packet->card;
    uint8_t *id = card + CARD_MAC;
    if (memcmp(packet->signature, s_signature, sizeof(s_signature)) ||
        (id[0] & 3) != 2 || !memcmp(id, s_offer.card + CARD_MAC, 6) ||
        !terminated(card + 0x10, 0x16) || !terminated(card + 0x26, 0x38))
        return;
    for (unsigned i = 0; i < s_seen_count; i++)
        if (!memcmp(id, s_seen[i], 6))
            return;
    if (s_seen_count == PEER_LIMIT || !gWirelessMenuWork ||
        (TestContextFlagBit(0) && TestContextFlagBit(1) && TestContextFlagBit(2)) ||
        !IsPlayerCardValid(card))
        return;

    /* The original routine applies duplicate rules, assigns the slot and updates the UI. */
    const uint8_t previous_count = gWirelessMenuWork[4];
    AddReceivedPlayerCard(card);
    if (gWirelessMenuWork[4] != previous_count) {
        memcpy(s_seen[s_seen_count++], id, 6);
        LOG("avatar: received a peer card over local Wi-Fi");
    }
}

static void inject_local_cards(void)
{
    if (!s_local_enabled || s_local_next >= KH_AVATAR_LOCAL_CARDS || !gWirelessMenuWork)
        return;
    if (gWirelessMenuWork[4] >= LOCAL_SLOTS)
        return;
    uint8_t card[CARD_SIZE];
    kh_avatar_local_make(card, s_local_base, s_local_serial + (unsigned)s_local_next);
    if (!IsPlayerCardValid(card)) {
        if (!s_local_invalid)
            LOG("avatar: local Tag card template is not valid; local cards stopped");
        s_local_invalid = 1;
        s_local_enabled = 0;
        return;
    }
    const uint8_t previous_count = gWirelessMenuWork[4];
    AddReceivedPlayerCard(card);
    if (gWirelessMenuWork[4] != previous_count) {
        s_local_next++;
        s_local_sent++;
        LOG("avatar: added local Tag card %d of %d", s_local_sent, LOCAL_SLOTS);
        return;
    }
    /* Byte 0xe0 bit 2 is the Tag panel's busy flag: retry the same card next frame. */
    if (gWirelessMenuWork[4] < LOCAL_SLOTS && !(gWirelessMenuWork[0xe0] & 4))
        s_local_next++; /* duplicate or rejected: try the next key */
}

int __wrap_TickConnectState(void)
{
    static unsigned s_tick_trace;
    const int trace = s_tick_trace < 6;
    if (trace)
        kh_go_trace("tick enter", (int)s_tick_trace);
    inject_local_cards();
    if (trace)
        kh_go_trace("tick local injected", gWirelessMenuWork ? gWirelessMenuWork[4] : -1);
    if (s_active) {
        const uint64_t now = sceKernelGetProcessTimeWide();
        if (now >= s_next_offer) {
            s_next_offer = now + 1000000;
            send_offer();
        }
        for (int attempt = 0; s_ip && attempt < 4; attempt++) {
            union {
                AvatarPacket packet;
                uint8_t bytes[sizeof(AvatarPacket) + 1];
            } input;
            SceNetSockaddrIn sender;
            unsigned int size = sizeof(sender);
            int length = sceNetRecvfrom(s_socket, input.bytes, sizeof(input.bytes), SCE_NET_MSG_DONTWAIT,
                                        (SceNetSockaddr *)&sender, &size);
            if (length < 0)
                break;
            if (length == (int)sizeof(input.packet) && size >= sizeof(sender) &&
                sender.sin_family == SCE_NET_AF_INET && sender.sin_addr.s_addr != s_ip &&
                sender.sin_port == sceNetHtons(AVATAR_PORT) &&
                (sender.sin_addr.s_addr & s_mask) == (s_ip & s_mask))
                receive_card(&input.packet);
        }
    }
    if (trace)
        kh_go_trace("tick game call", (int)s_tick_trace);
    {
        const int result = __real_TickConnectState();
        if (trace) {
            kh_go_trace("tick done", result);
            s_tick_trace++;
        }
        return result;
    }
}

static void confirm_card_progress(void)
{
    /* Match the 0x6e confirm loop: selectedCard/slotIndex at 0xec selects the card at
     * 0xcf58 for the bonus and counter updates before its history record is appended. */
    const int slot = 0;
    memcpy(gWirelessMenuWork + CTX_SELECTED_CARD, &slot, sizeof(slot));
    ApplyWirelessCardProgressBonus();
    UpdatePlayerCounter();
}

static void complete_local_history(void)
{
    if (!s_local_enabled || s_local_filled)
        return;
    s_local_filled = 1;
    const int have_ctx = gWirelessMenuWork != NULL;
    uint8_t saved_card[CARD_SIZE];
    int saved_selected = 0;
    if (have_ctx) {
        memcpy(saved_card, gWirelessMenuWork + CTX_CARDS, CARD_SIZE);
        memcpy(&saved_selected, gWirelessMenuWork + CTX_SELECTED_CARD, sizeof(saved_selected));
    }
    unsigned added = 0;
    for (unsigned i = 0; i < KH_AVATAR_LOCAL_CARDS; i++) {
        uint8_t card[CARD_SIZE];
        kh_avatar_local_make(card, s_local_base, s_local_serial + i);
        if (!IsPlayerCardValid(card)) {
            LOG("avatar: local Tag card %u failed validation; history fill stopped", i);
            break;
        }
        if (have_ctx) {
            memcpy(gWirelessMenuWork + CTX_CARDS, card, CARD_SIZE);
            confirm_card_progress();
        }
        DispatchContextCommand(0x80000001u, (uint32_t)(uintptr_t)card, 0, NULL);
        added++;
    }
    if (have_ctx) {
        memcpy(gWirelessMenuWork + CTX_CARDS, saved_card, CARD_SIZE);
        memcpy(gWirelessMenuWork + CTX_SELECTED_CARD, &saved_selected, sizeof(saved_selected));
    }
    LOG("avatar: local Tag history: %d slot cards, %u history cards added", s_local_sent, added);
}

void __wrap_FreePanelBuffers(void)
{
    complete_local_history();
    kh_avatar_lan_end();
    __real_FreePanelBuffers();
}

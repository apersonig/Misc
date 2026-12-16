#ifndef FAKE_PSP2_NET_NETCTL_H
#define FAKE_PSP2_NET_NETCTL_H
#include <stdint.h>

typedef struct { void *memory; int size; int flags; } SceNetInitParam;
typedef struct { uint32_t s_addr; } SceNetInAddr;
typedef struct {
    uint8_t sin_len;
    uint8_t sin_family;
    uint16_t sin_port;
    SceNetInAddr sin_addr;
    uint8_t sin_zero[8];
} SceNetSockaddr;
typedef SceNetSockaddr SceNetSockaddrIn;
typedef struct { char ip_address[16]; char netmask[16]; } SceNetCtlInfo;

#define SCE_NET_AF_INET 2
#define SCE_NET_SOCK_DGRAM 2
#define SCE_NET_IPPROTO_UDP 17
#define SCE_NET_SOL_SOCKET 0xffff
#define SCE_NET_SO_BROADCAST 0x1009
#define SCE_NET_MSG_DONTWAIT 0x80
#define SCE_NET_ERROR_ENOTINIT ((int)0x80410206)
#define SCE_NETCTL_STATE_CONNECTED 1
#define SCE_NETCTL_INFO_GET_IP_ADDRESS 1
#define SCE_NETCTL_INFO_GET_NETMASK 2

uint16_t sceNetHtons(uint16_t port);
long long sceNetShowNetstat(void);
int sceNetInit(SceNetInitParam *param);
void sceNetTerm(void);
int sceNetCtlInit(void);
void sceNetCtlTerm(void);
int sceNetCtlInetGetState(int *state);
int sceNetCtlInetGetInfo(int code, SceNetCtlInfo *info);
int sceNetSocket(const char *name, int domain, int type, int protocol);
int sceNetSetsockopt(int socket, int level, int option, const void *value, unsigned size);
int sceNetBind(int socket, const SceNetSockaddr *address, unsigned size);
int sceNetSendto(int socket, const void *data, unsigned size, int flags,
                 const SceNetSockaddr *address, unsigned address_size);
int sceNetRecvfrom(int socket, void *data, unsigned size, int flags,
                   SceNetSockaddr *address, unsigned *address_size);
int sceNetSocketClose(int socket);
int sceNetInetPton(int family, const char *text, SceNetInAddr *address);
#endif

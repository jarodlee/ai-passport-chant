#pragma once
#include <stdbool.h>
#include <stdint.h>
#define CHANT_LAN_MAX 16
typedef struct {
    uint32_t ip;
    uint8_t mac[6];
    char name[32];
} chant_lan_peer_t;
typedef struct {
    bool scanning, failed, limited;
    unsigned count, progress;
    chant_lan_peer_t peers[CHANT_LAN_MAX];
} chant_lan_state_t;
void chant_lan_scan(void);
void chant_lan_cancel(void);
void chant_lan_snapshot(chant_lan_state_t *out);

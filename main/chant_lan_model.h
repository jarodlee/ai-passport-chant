#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
bool chant_lan_range(uint32_t ip, uint32_t mask, uint32_t *first, uint32_t *last, bool *limited);
bool chant_lan_name(const uint8_t *packet, size_t size, uint16_t id, char name[32]);
size_t chant_lan_reverse_query(uint32_t host_ip, uint8_t packet[80]);
bool chant_lan_ptr(const uint8_t *packet, size_t size, char name[32]);

#include "chant_lan.h"
#include "chant_lan_model.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/etharp.h"
#include "lwip/sockets.h"
#include "lwip/tcpip.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static chant_lan_state_t state;
static atomic_bool cancel_scan;
static uint32_t allowed_network, allowed_mask;
static void collect(uint32_t ip, const uint8_t *mac, const char *name) {
    portENTER_CRITICAL(&lock);
    if (atomic_load(&cancel_scan) || !allowed_mask || (ip & allowed_mask) != allowed_network) {
        portEXIT_CRITICAL(&lock);
        return;
    }
    unsigned i = 0;
    for (; i < state.count; i++)
        if (state.peers[i].ip == ip)
            break;
    if (i < CHANT_LAN_MAX) {
        if (i == state.count)
            state.count++;
        state.peers[i].ip = ip;
        if (mac)
            memcpy(state.peers[i].mac, mac, 6);
        if (name)
            snprintf(state.peers[i].name, sizeof(state.peers[i].name), "%s", name);
    } else
        state.limited = true;
    portEXIT_CRITICAL(&lock);
}
/* All ARP access is serialized onto the lwIP core, never the LVGL task. */
typedef struct {
    SemaphoreHandle_t done;
    int index;
    uint32_t local, target;
    bool valid;
} arp_job_t;
static void arp_step(void *arg) {
    arp_job_t *j = arg;
    struct netif *n = netif_get_by_index((u8_t)j->index);
    j->valid = n && netif_is_up(n) && netif_ip4_addr(n)->addr == j->local;
    if (j->valid) {
        if (j->target) {
            ip4_addr_t ip = {.addr = j->target};
            etharp_request(n, &ip);
        }
        for (unsigned i = 0; i < ARP_TABLE_SIZE; i++) {
            ip4_addr_t *ip;
            struct netif *owner;
            struct eth_addr *mac;
            if (etharp_get_entry(i, &ip, &owner, &mac) && owner == n)
                collect(ip->addr, mac->addr, NULL);
        }
    }
    xSemaphoreGive(j->done);
}
static bool step(arp_job_t *j, uint32_t target) {
    j->target = target;
    if (tcpip_callback(arp_step, j) != ERR_OK)
        return false;
    xSemaphoreTake(j->done, portMAX_DELAY);
    return j->valid;
}
static void lookup_names(arp_job_t *job) {
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0)
        return;
    struct timeval timeout = {.tv_sec = 0, .tv_usec = 120000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    uint8_t query[50] = {0};
    query[2] = 0;
    query[5] = 1;
    query[12] = 32;
    uint8_t raw[16] = {'*', 0};
    for (unsigned i = 0; i < 16; i++) {
        query[13 + i * 2] = 'A' + (raw[i] >> 4);
        query[14 + i * 2] = 'A' + (raw[i] & 15);
    }
    query[47] = 0x21;
    query[49] = 1;
    chant_lan_state_t peers;
    chant_lan_snapshot(&peers);
    for (unsigned i = 0; i < peers.count && !atomic_load(&cancel_scan); i++) {
        if (peers.peers[i].ip == job->local)
            continue;
        if (!step(job, 0))
            break;
        uint16_t id = (uint16_t)(0x5100 + i);
        query[0] = id >> 8;
        query[1] = id;
        struct sockaddr_in dest = {
            .sin_family = AF_INET, .sin_port = htons(137), .sin_addr.s_addr = peers.peers[i].ip};
        if (sendto(fd, query, sizeof(query), 0, (struct sockaddr *)&dest, sizeof(dest)) < 0)
            continue;
        uint8_t reply[576];
        struct sockaddr_in from;
        socklen_t size = sizeof(from);
        int got = recvfrom(fd, reply, sizeof(reply), 0, (struct sockaddr *)&from, &size);
        char name[32];
        if (got > 0 && from.sin_addr.s_addr == dest.sin_addr.s_addr &&
            from.sin_port == dest.sin_port && chant_lan_name(reply, (size_t)got, id, name)) {
            collect(dest.sin_addr.s_addr, NULL, name);
            continue;
        }
        if (atomic_load(&cancel_scan) || !step(job, 0))
            break;
        uint8_t ptr[80];
        size_t length = chant_lan_reverse_query(ntohl(dest.sin_addr.s_addr), ptr);
        dest.sin_port = htons(5353);
        if (sendto(fd, ptr, length, 0, (struct sockaddr *)&dest, sizeof(dest)) < 0)
            continue;
        size = sizeof(from);
        got = recvfrom(fd, reply, sizeof(reply), 0, (struct sockaddr *)&from, &size);
        if (got > 0 && from.sin_addr.s_addr == dest.sin_addr.s_addr &&
            from.sin_port == dest.sin_port && chant_lan_ptr(reply, (size_t)got, name))
            collect(dest.sin_addr.s_addr, NULL, name);
    }
    close(fd);
}
static void worker(void *unused) {
    (void)unused;
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t info = {0};
    wifi_ap_record_t ap;
    bool ok = sta && esp_wifi_sta_get_ap_info(&ap) == ESP_OK &&
              esp_netif_get_ip_info(sta, &info) == ESP_OK && info.ip.addr;
    arp_job_t j = {.done = xSemaphoreCreateBinary(),
                   .index = sta ? esp_netif_get_netif_impl_index(sta) : 0,
                   .local = info.ip.addr};
    if (!j.done)
        ok = false;
    if (ok) {
        portENTER_CRITICAL(&lock);
        allowed_mask = info.netmask.addr;
        allowed_network = info.ip.addr & allowed_mask;
        portEXIT_CRITICAL(&lock);
        uint8_t mac[6];
        if (esp_wifi_get_mac(WIFI_IF_STA, mac) == ESP_OK)
            collect(info.ip.addr, mac, "AI Passport");
        uint32_t local = ntohl(info.ip.addr), first = 0, last = 0;
        bool limited = false;
        ok = chant_lan_range(local, ntohl(info.netmask.addr), &first, &last, &limited);
        portENTER_CRITICAL(&lock);
        state.limited = limited;
        portEXIT_CRITICAL(&lock);
        if (ok && info.gw.addr)
            ok = step(&j, info.gw.addr);
        for (uint32_t ip = first; ok && ip <= last && !atomic_load(&cancel_scan); ip++) {
            if (ip != local)
                ok = step(&j, htonl(ip));
            portENTER_CRITICAL(&lock);
            state.progress = (unsigned)((ip - first + 1) * 100 / (last - first + 1));
            portEXIT_CRITICAL(&lock);
            vTaskDelay(pdMS_TO_TICKS(30));
        }
        if (ok && !atomic_load(&cancel_scan)) {
            vTaskDelay(pdMS_TO_TICKS(200));
            ok = step(&j, 0);
        }
    }
    if (ok && !atomic_load(&cancel_scan))
        lookup_names(&j);
    if (j.done)
        vSemaphoreDelete(j.done);
    portENTER_CRITICAL(&lock);
    state.failed = !ok;
    state.scanning = false;
    portEXIT_CRITICAL(&lock);
    vTaskDelete(NULL);
}
void chant_lan_scan(void) {
    portENTER_CRITICAL(&lock);
    bool busy = state.scanning;
    if (!busy) {
        memset(&state, 0, sizeof(state));
        state.scanning = true;
    }
    portEXIT_CRITICAL(&lock);
    if (busy)
        return;
    atomic_store(&cancel_scan, false);
    if (xTaskCreate(worker, "chant_lan", 4096, NULL, 2, NULL) != pdPASS) {
        portENTER_CRITICAL(&lock);
        state.scanning = false;
        state.failed = true;
        portEXIT_CRITICAL(&lock);
    }
}
void chant_lan_cancel(void) {
    atomic_store(&cancel_scan, true);
    portENTER_CRITICAL(&lock);
    state.count = 0;
    portEXIT_CRITICAL(&lock);
}
void chant_lan_snapshot(chant_lan_state_t *out) {
    portENTER_CRITICAL(&lock);
    *out = state;
    portEXIT_CRITICAL(&lock);
}

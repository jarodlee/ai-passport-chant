#include "chant_lan_model.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    uint32_t a, b;
    bool limited;
    assert(chant_lan_range(0xc0a80105, 0xffffff00, &a, &b, &limited) && a == 0xc0a80101 &&
           b == 0xc0a801fe && !limited);
    assert(chant_lan_range(0x0a020345, 0xffff0000, &a, &b, &limited) && a == 0x0a020301 &&
           b == 0x0a0203fe && limited);
    assert(chant_lan_range(0xc0a80185, 0xffffff80, &a, &b, &limited) && a == 0xc0a80181 &&
           b == 0xc0a801fe);
    assert(!chant_lan_range(0xc0a80105, 0xffffffff, &a, &b, &limited));
    assert(!chant_lan_range(0xc0a80105, 0xff00ff00, &a, &b, &limited));
    uint8_t p[64] = {0x51, 0, 0x80, 0, 0, 0, 0, 1};
    p[13] = 0;
    p[14] = 0x21;
    p[22] = 19;
    p[23] = 1;
    memset(p + 24, ' ', 15);
    memcpy(p + 24, "DESKTOP", 7);
    p[39] = 0;
    p[40] = 0;
    p[41] = 0;
    char name[32];
    assert(chant_lan_name(p, 42, 0x5100, name) && strcmp(name, "DESKTOP") == 0);
    assert(!chant_lan_name(p, 41, 0x5100, name));
    assert(!chant_lan_name(p, 42, 0x5101, name));
    p[40] = 0x80;
    assert(!chant_lan_name(p, 42, 0x5100, name));
    uint8_t query[80];
    size_t length = chant_lan_reverse_query(0xc0a80105, query);
    assert(length > 12 && query[12] == 1 && query[13] == '5' && query[length - 3] == 12);
    uint8_t ptr[64] = {0, 0, 0x80, 0, 0, 0, 0, 1};
    ptr[14] = 12;
    ptr[22] = 12;
    ptr[23] = 4;
    memcpy(ptr + 24, "host", 4);
    ptr[28] = 5;
    memcpy(ptr + 29, "local", 5);
    ptr[34] = 0;
    assert(chant_lan_ptr(ptr, 35, name) && strcmp(name, "host.local") == 0);
    assert(!chant_lan_ptr(ptr, 34, name));
    ptr[23] = 0xc0;
    ptr[24] = 23;
    assert(!chant_lan_ptr(ptr, 35, name));
    puts("LAN scope bounds and bounded NetBIOS hostname decoding: PASS");
}

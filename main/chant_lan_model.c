#include "chant_lan_model.h"
#include <string.h>
bool chant_lan_range(uint32_t ip, uint32_t mask, uint32_t *first, uint32_t *last, bool *limited) {
    uint32_t hosts = ~mask;
    if (!ip || !mask || hosts < 3 || (hosts & (hosts + 1)))
        return false;
    *first = (ip & mask) + 1;
    *last = (ip | hosts) - 1;
    *limited = hosts > 255;
    if (*limited) {
        *first = (ip & 0xffffff00u) + 1;
        *last = (ip & 0xffffff00u) + 254;
    }
    return true;
}
static unsigned word(const uint8_t *p) { return (unsigned)p[0] * 256 + p[1]; }
static bool skip(const uint8_t *p, size_t n, size_t *pos) {
    for (unsigned hops = 0; hops < 128 && *pos < n; hops++) {
        unsigned l = p[(*pos)++];
        if (!l)
            return true;
        if ((l & 0xc0) == 0xc0) {
            if (*pos >= n)
                return false;
            (*pos)++;
            return true;
        }
        if (l > 63 || l > n - *pos)
            return false;
        *pos += l;
    }
    return false;
}
bool chant_lan_name(const uint8_t *p, size_t n, uint16_t id, char out[32]) {
    out[0] = 0;
    if (n < 12 || word(p) != id || !(p[2] & 0x80) || (p[3] & 15) || word(p + 4) > 1 ||
        word(p + 6) > 16)
        return false;
    size_t pos = 12;
    if (word(p + 4)) {
        if (!skip(p, n, &pos) || n - pos < 4)
            return false;
        pos += 4;
    }
    for (unsigned a = 0; a < word(p + 6); a++) {
        if (!skip(p, n, &pos) || n - pos < 10)
            return false;
        unsigned type = word(p + pos), len = word(p + pos + 8);
        pos += 10;
        if (len > n - pos)
            return false;
        if (type == 0x21 && len >= 1) {
            unsigned count = p[pos];
            if (count > (len - 1) / 18)
                return false;
            for (unsigned i = 0; i < count; i++) {
                const uint8_t *s = p + pos + 1 + i * 18;
                if (s[15] != 0 || (s[16] & 0x80))
                    continue;
                unsigned k = 15;
                while (k && s[k - 1] == ' ')
                    k--;
                bool printable = k > 0;
                for (unsigned j = 0; j < k; j++)
                    if (s[j] < 32 || s[j] > 126)
                        printable = false;
                if (printable) {
                    memcpy(out, s, k);
                    out[k] = 0;
                    return true;
                }
            }
        }
        pos += len;
    }
    return false;
}
size_t chant_lan_reverse_query(uint32_t ip, uint8_t p[80]) {
    memset(p, 0, 80);
    p[5] = 1;
    size_t pos = 12;
    for (unsigned i = 0; i < 4; i++) {
        unsigned v = (ip >> (i * 8)) & 255;
        char digits[3];
        unsigned k = 0;
        do {
            digits[k++] = (char)('0' + v % 10);
            v /= 10;
        } while (v);
        p[pos++] = (uint8_t)k;
        while (k)
            p[pos++] = (uint8_t)digits[--k];
    }
    static const uint8_t tail[] = {7,   'i', 'n', '-', 'a', 'd', 'd', 'r', 4,
                                   'a', 'r', 'p', 'a', 0,   0,   12,  0,   1};
    memcpy(p + pos, tail, sizeof(tail));
    return pos + sizeof(tail);
}
bool chant_lan_ptr(const uint8_t *p, size_t n, char out[32]) {
    out[0] = 0;
    if (n < 12 || word(p) != 0 || !(p[2] & 0x80) || (p[3] & 15) || word(p + 4) > 1 ||
        word(p + 6) > 16)
        return false;
    size_t pos = 12;
    if (word(p + 4)) {
        if (!skip(p, n, &pos) || n - pos < 4)
            return false;
        pos += 4;
    }
    for (unsigned a = 0; a < word(p + 6); a++) {
        if (!skip(p, n, &pos) || n - pos < 10)
            return false;
        unsigned type = word(p + pos), len = word(p + pos + 8);
        pos += 10;
        if (len > n - pos)
            return false;
        if (type == 12 && len) {
            size_t at = pos, used = 0;
            bool ended = false;
            for (unsigned hop = 0; hop < 16 && at < n; hop++) {
                unsigned l = p[at++];
                if (!l) {
                    ended = true;
                    break;
                }
                if ((l & 0xc0) == 0xc0) {
                    if (at >= n)
                        return false;
                    at = ((l & 63) << 8) | p[at];
                    continue;
                }
                if (l > 63 || l > n - at || used + l + (used ? 1 : 0) > 31)
                    return false;
                if (used)
                    out[used++] = '.';
                for (unsigned i = 0; i < l; i++) {
                    unsigned c = p[at++];
                    if (c < 33 || c > 126)
                        return false;
                    out[used++] = (char)c;
                }
            }
            out[used] = 0;
            if (ended && used)
                return true;
            out[0] = 0;
            return false;
        }
        pos += len;
    }
    return false;
}

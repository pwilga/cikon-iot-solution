#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "lwip/ip6_addr.h"

#include "ipv6_helpers.h"

void ipv6_address_text(char *buf, size_t len, const ipv6_address_t *address) {
    ip6_addr_t ip;
    memcpy(ip.addr, address->bytes, sizeof(ip.addr));
    ip6_addr_clear_zone(&ip);
    if (ip6addr_ntoa_r(&ip, buf, (int)len) == NULL) {
        if (len > 0) {
            buf[0] = '\0';
        }
        return;
    }

    // lwIP writes the hex digits in capitals
    for (char *c = buf; *c; c++) {
        *c = (char)tolower((unsigned char)*c);
    }
}

void ipv6_prefix_text(char *buf, size_t len, const ipv6_address_t *prefix, uint8_t bits) {
    const uint8_t *bytes = prefix->bytes;
    buf[0] = '\0';
    if (bits == 0) {
        return;
    }

    int groups = (bits + 15) / 16;
    while (groups > 0 && bytes[groups * 2 - 2] == 0 && bytes[groups * 2 - 1] == 0) {
        groups--;
    }
    size_t at = 0;
    for (int i = 0; i < groups && at < len; i++) {
        at += snprintf(&buf[at], len - at, "%s%x", i ? ":" : "",
                       (bytes[i * 2] << 8) | bytes[i * 2 + 1]);
    }
    if (at < len) {
        snprintf(&buf[at], len - at, "%s/%u", groups < 8 ? "::" : "", bits);
    }
}

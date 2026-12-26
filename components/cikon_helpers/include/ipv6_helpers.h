#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Room for the longest address and prefix as text, with the terminating zero
#define IPV6_ADDRESS_TEXT_SIZE 40
#define IPV6_PREFIX_TEXT_SIZE 44

// An IPv6 address or prefix: its 16 bytes in network order
typedef struct {
    uint8_t bytes[16];
} ipv6_address_t;

/**
 * @brief An IPv6 address as text, the longest run of zero groups shortened to "::".
 *
 * @param[out] buf "fe80::4c2a:91ff:fe03:22c1"; empty when it does not fit
 * @param[in] len Size of buf, IPV6_ADDRESS_TEXT_SIZE for any address
 * @param[in] address The address
 */
void ipv6_address_text(char *buf, size_t len, const ipv6_address_t *address);

/**
 * @brief An IPv6 prefix as text, the zero groups at its end shortened to "::".
 *
 * @param[out] buf "64:ff9b::/96"; empty when bits is 0
 * @param[in] len Size of buf, IPV6_PREFIX_TEXT_SIZE for any prefix
 * @param[in] prefix The prefix
 * @param[in] bits The length of the prefix
 */
void ipv6_prefix_text(char *buf, size_t len, const ipv6_address_t *prefix, uint8_t bits);

#ifdef __cplusplus
}
#endif

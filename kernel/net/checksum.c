#include <stddef.h>
#include <stdint.h>

#include <kernel/net_proto.h>

uint32_t net_checksum_add(uint32_t sum, const void *data, size_t length)
{
    const uint8_t *bytes = data;

    while (length >= 2u) {
        sum += ((uint32_t)bytes[0] << 8) | (uint32_t)bytes[1];
        bytes += 2;
        length -= 2u;
    }
    if (length != 0) {
        sum += (uint32_t)bytes[0] << 8;
    }
    return sum;
}

uint16_t net_checksum_finish(uint32_t sum)
{
    while ((sum >> 16) != 0) {
        sum = (sum & 0xFFFFu) + (sum >> 16);
    }
    return (uint16_t)(~sum & 0xFFFFu);
}

uint16_t net_checksum(const void *data, size_t length, uint32_t seed)
{
    return net_checksum_finish(net_checksum_add(seed, data, length));
}

uint32_t net_checksum_pseudo4(uint32_t source, uint32_t destination,
                              uint8_t protocol, uint16_t length,
                              uint32_t seed)
{
    seed += (source >> 16) & 0xFFFFu;
    seed += source & 0xFFFFu;
    seed += (destination >> 16) & 0xFFFFu;
    seed += destination & 0xFFFFu;
    seed += protocol;
    seed += length;
    return seed;
}

uint32_t net_checksum_pseudo6(const uint8_t source[16],
                              const uint8_t destination[16],
                              uint8_t protocol, uint32_t length,
                              uint32_t seed)
{
    seed = net_checksum_add(seed, source, 16u);
    seed = net_checksum_add(seed, destination, 16u);
    seed += (uint16_t)((length >> 16) & 0xFFFFu);
    seed += (uint16_t)(length & 0xFFFFu);
    seed += protocol;
    return seed;
}

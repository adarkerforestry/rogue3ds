#include "dc_save.h"

#include <stdint.h>
#include <string.h>

enum { MARK_SIZE = 5, VERSION_BASE = '1', TRAILER_SIZE = 10 };

const DcSaveFormat dc_save_moria = { { 'M', 'R', '3', 'D', 'S' }, 1024 };
const DcSaveFormat dc_save_rogue = { { 'R', 'G', '3', 'D', 'S' }, 4096 };

/* CRC-32, a byte at a time from a table: the player waits while a save is sealed, if only briefly.
 */
static uint32_t crc_more(uint32_t crc, const uint8_t *data, size_t size)
{
    static uint32_t table[256];
    if (table[1] == 0) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int bit = 0; bit < 8; bit++) {
                c = (c >> 1) ^ (UINT32_C(0xedb88320) & (0u - (c & 1u)));
            }
            table[i] = c;
        }
    }
    while (size-- > 0) {
        crc = (crc >> 8) ^ table[(crc ^ *data++) & 255];
    }
    return crc;
}

static bool valid_fixes(int fixes) { return fixes >= 0 && fixes <= UINT8_MAX - VERSION_BASE; }

bool dc_save_seal_memory(void *payload, size_t size, const DcSaveFormat *format, int fixes)
{
    if (!valid_fixes(fixes) || size < format->minimum_payload) {
        return false;
    }
    uint8_t *tail = (uint8_t *)payload + size;
    const uint32_t crc = ~crc_more(UINT32_MAX, payload, size);
    memcpy(tail, format->mark, MARK_SIZE);
    tail[5] = (uint8_t)(VERSION_BASE + fixes);
    for (int i = 0; i < 4; i++) {
        tail[6 + i] = (uint8_t)(crc >> (8 * i));
    }
    return true;
}

bool dc_save_verify_memory(const void *data, size_t size, const DcSaveFormat *format, int *fixes)
{
    if (size < TRAILER_SIZE || size - TRAILER_SIZE < format->minimum_payload) {
        return false;
    }
    const uint8_t *tail = (const uint8_t *)data + size - TRAILER_SIZE;
    const uint32_t crc = ~crc_more(UINT32_MAX, data, size - TRAILER_SIZE);
    if (memcmp(tail, format->mark, MARK_SIZE) != 0 || tail[5] < VERSION_BASE
        || crc
               != ((uint32_t)tail[6] | (uint32_t)tail[7] << 8 | (uint32_t)tail[8] << 16
                   | (uint32_t)tail[9] << 24)) {
        return false;
    }
    if (fixes) {
        *fixes = tail[5] - VERSION_BASE;
    }
    return true;
}

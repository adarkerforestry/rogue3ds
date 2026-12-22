#ifndef DC_SAVE_H
#define DC_SAVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    unsigned char mark[5];
    size_t minimum_payload;
} DcSaveFormat;

extern const DcSaveFormat dc_save_moria;
extern const DcSaveFormat dc_save_rogue;

/* Verification returns the fixes version on success. Sealing writes DC_SAVE_TRAILER bytes after the
 * payload: leave room for them. */
#define DC_SAVE_TRAILER 10
bool dc_save_seal_memory(void *payload, size_t size, const DcSaveFormat *format, int fixes);
bool dc_save_verify_memory(const void *data, size_t size, const DcSaveFormat *format, int *fixes);

#endif

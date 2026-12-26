/* CRC-32 checksums for game state allocation sizes and network data. */

#ifndef CRC_H
#define CRC_H

#include "base_definitions.h"

/* Starts the checksum with all bits set. */
void crc32_begin(dword *crc_reference);

/* Updates the checksum in place, without a final inversion. A nonpositive byte count leaves it unchanged. */
void crc32_add_bytes(dword *crc_reference, void const *buffer, long buffer_size);

#endif

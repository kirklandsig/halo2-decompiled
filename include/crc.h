/* CRC-32 checksums: start one with crc32_begin, then add any number of buffers. */

#ifndef CRC_H
#define CRC_H

void crc32_begin(dword *crc_reference);
void crc32_add_bytes(dword *crc_reference, void const *buffer, long buffer_size);

#endif

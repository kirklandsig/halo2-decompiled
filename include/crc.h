/* CRC.H: CRC-32 checksums */

#ifndef CRC_H
#define CRC_H

void crc32_begin(dword *crc_reference);
void crc32_add_bytes(dword *crc_reference, void const *buffer, long buffer_size);

#endif

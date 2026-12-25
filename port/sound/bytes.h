/* Little-endian numbers in bytes: the game's samples, wave files and the
   containers of its music. */
#ifndef PORT_SOUND_BYTES_H
#define PORT_SOUND_BYTES_H

#include <stdint.h>

static inline uint16_t sound_le16(const unsigned char *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static inline uint32_t sound_le32(const unsigned char *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static inline void sound_put_le32(unsigned char *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        p[i] = (unsigned char)(value >> (8 * i));
}

#endif

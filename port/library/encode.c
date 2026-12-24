/* Encode the RFC 1951 compressed format inside the game's RFC 1950 container. */
#include "format.h"
#include <stdlib.h>
#include <string.h>

enum { window_size = 32768, bucket_count = 16384, longest_match = 258 };

struct history {
    int head[bucket_count];
    int previous[window_size];
};

struct writer {
    byte *output;
    size_t capacity;
    size_t used;
    unsigned pending;
    unsigned bits;
};

static void write_bits(struct writer *w, unsigned value, unsigned width)
{
    w->pending |= value << w->bits;
    w->bits += width;
    while (w->bits >= 8) {
        if (w->used < w->capacity)
            w->output[w->used] = (byte)w->pending;
        ++w->used;
        w->pending >>= 8;
        w->bits -= 8;
    }
}

static void write_code(struct writer *w, unsigned code, unsigned width)
{
    unsigned reversed = 0;
    for (unsigned i = 0; i < width; ++i) {
        reversed = reversed * 2 + (code & 1);
        code >>= 1;
    }
    write_bits(w, reversed, width);
}

static void write_fixed(struct writer *w, unsigned symbol)
{
    if (symbol < 144)
        write_code(w, 48 + symbol, 8);
    else if (symbol < 256)
        write_code(w, 400 + symbol - 144, 9);
    else if (symbol < 280)
        write_code(w, symbol - 256, 7);
    else
        write_code(w, 192 + symbol - 280, 8);
}

static unsigned range_index(const struct code_range *ranges, unsigned last, unsigned value)
{
    while (value < ranges[last].first)
        --last;
    return last;
}

static void write_match(struct writer *w, unsigned length, unsigned distance)
{
    unsigned l = range_index(length_range, 28, length);
    unsigned d = range_index(distance_range, 29, distance);
    write_fixed(w, 257 + l);
    write_bits(w, length - length_range[l].first, length_range[l].extra);
    write_code(w, d, 5);
    write_bits(w, distance - distance_range[d].first, distance_range[d].extra);
}

static unsigned bucket(const byte *p)
{
    return ((p[0] * 251u + p[1]) * 251u + p[2]) & (bucket_count - 1);
}

static size_t fixed_block(byte *out, size_t capacity, const byte *in, int size,
                          struct history *h, int attempts)
{
    struct writer w = {out, capacity, 0, 0, 0};
    memset(h->head, -1, sizeof(h->head));
    write_bits(&w, 3, 3);
    for (int pos = 0; pos < size;) {
        int best = 2, distance = 0;
        int limit = size - pos < longest_match ? size - pos : longest_match;
        if (limit >= 3) {
            int at = h->head[bucket(in + pos)];
            for (int i = 0; i < attempts && at >= 0 && pos - at <= window_size; ++i) {
                if (in[at + best] == in[pos + best]) {
                    int n = 0;
                    while (n < limit && in[at + n] == in[pos + n])
                        ++n;
                    if (n > best) {
                        best = n;
                        distance = pos - at;
                        if (best == limit)
                            break;
                    }
                }
                at = h->previous[at & (window_size - 1)];
            }
        }
        int count = 1;
        if (distance) {
            write_match(&w, best, distance);
            count = best;
        } else {
            write_fixed(&w, in[pos]);
        }
        for (int end = pos + count; pos < end; ++pos) {
            if (size - pos >= 3) {
                unsigned index = bucket(in + pos);
                h->previous[pos & (window_size - 1)] = h->head[index];
                h->head[index] = pos;
            }
        }
    }
    write_fixed(&w, 256);
    if (w.bits)
        write_bits(&w, 0, 8 - w.bits);
    return w.used;
}

static size_t stored_size(size_t size)
{
    size_t blocks = size ? (size + 65534) / 65535 : 1;
    return size + 5 * blocks;
}

static void store_blocks(byte *out, const byte *in, size_t size)
{
    do {
        unsigned count = size < 65535 ? size : 65535;
        *out++ = (byte)(size == count);
        *out++ = (byte)count;
        *out++ = (byte)(count >> 8);
        *out++ = (byte)~count;
        *out++ = (byte)((count ^ 0xffff) >> 8);
        if (count) {
            memcpy(out, in, count);
            in += count;
            out += count;
        }
        size -= count;
    } while (size);
}

long __stdcall zlib_pack_buffer(byte *destination, long *destination_size, const byte *source, long source_size,
                               long level, block_allocate allocate, block_free release, void *opaque)
{
    if (level == -1)
        level = 6;
    if (!destination_size || !destination || source_size < 0 || (!source && source_size) ||
        level < 0 || level > 9 || !!allocate != !!release)
        return -2;
    if (*destination_size < 6)
        return -5;

    size_t room = (size_t)*destination_size - 6;
    size_t stored = stored_size(source_size);
    size_t used = stored;
    if (level) {
        struct history *h = allocate ? allocate(opaque, 1, sizeof(*h)) : malloc(sizeof(*h));
        if (!h)
            return -4;
        static const int attempts[] = {0, 4, 8, 16, 24, 32, 64, 96, 128, 256};
        size_t trial_room = room < stored ? room : stored;
        used = fixed_block(destination + 2, trial_room, source, source_size, h, attempts[level]);
        if (release)
            release(opaque, h);
        else
            free(h);
    }
    if (stored <= used) {
        used = stored;
        if (used <= room)
            store_blocks(destination + 2, source, source_size);
    }
    if (used > room)
        return -5;
    unsigned hint = level <= 1 ? 0 : level <= 5 ? 1 : level <= 6 ? 2 : 3;
    unsigned header = 0x7800 | (hint << 6);
    header += (31 - header % 31) % 31;
    destination[0] = (byte)(header >> 8);
    destination[1] = (byte)header;
    dword sum = zlib_output_checksum_update(1, source, source_size);
    for (unsigned i = 0; i < 4; ++i)
        destination[2 + used + i] = (byte)(sum >> (24 - 8 * i));
    *destination_size = (long)(used + 6);
    return 0;
}

/* Write a zlib stream. Try one deflate block with fixed Huffman codes,
   then use stored blocks if they fit in as few bytes. The trial counts
   bytes even after it fills the output buffer. */
#include "format.h"
#include <stdlib.h>
#include <string.h>

enum { window_size = 32768, bucket_count = 16384, longest_match = 258 };

/* A bucket links positions with the same three-byte hash, newest first.
   Only links inside the sliding window can lead to a match. */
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

static void write_bits(struct writer *writer, unsigned value, unsigned width)
{
    writer->pending |= value << writer->bits;
    writer->bits += width;
    while (writer->bits >= 8) {
        if (writer->used < writer->capacity)
            writer->output[writer->used] = (byte)writer->pending;
        ++writer->used;
        writer->pending >>= 8;
        writer->bits -= 8;
    }
}

/* Deflate sends codes most significant bit first, other fields lowest
   bit first. Reverse only the codes before packing them. */
static void write_code(struct writer *writer, unsigned code, unsigned width)
{
    unsigned reversed = 0;
    for (unsigned i = 0; i < width; ++i) {
        reversed = reversed * 2 + (code & 1);
        code >>= 1;
    }
    write_bits(writer, reversed, width);
}

static void write_fixed(struct writer *writer, unsigned symbol)
{
    if (symbol < 144)
        write_code(writer, 48 + symbol, 8);
    else if (symbol < 256)
        write_code(writer, 400 + symbol - 144, 9);
    else if (symbol < 280)
        write_code(writer, symbol - 256, 7);
    else
        write_code(writer, 192 + symbol - 280, 8);
}

static unsigned range_index(const struct code_range *ranges, unsigned last, unsigned value)
{
    while (value < ranges[last].first)
        --last;
    return last;
}

static void write_match(struct writer *writer, unsigned length, unsigned distance)
{
    unsigned length_code = range_index(length_range, last_length - first_length, length);
    unsigned distance_code = range_index(distance_range, distance_codes - 1, distance);
    write_fixed(writer, first_length + length_code);
    write_bits(writer, length - length_range[length_code].first, length_range[length_code].extra);
    write_code(writer, distance_code, 5);
    write_bits(writer, distance - distance_range[distance_code].first, distance_range[distance_code].extra);
}

static unsigned bucket(const byte *p)
{
    return ((p[0] * 251u + p[1]) * 251u + p[2]) & (bucket_count - 1);
}

/* Three bytes is the shortest match. Keep the nearest on a tie. */
static int find_match(const struct history *history, const byte *input, int size, int position,
                      int attempts, int *distance)
{
    int best = 2;
    int limit = size - position < longest_match ? size - position : longest_match;
    if (limit < 3)
        return 0;

    int candidate = history->head[bucket(input + position)];
    for (int i = 0; i < attempts && candidate >= 0 && position - candidate <= window_size; ++i) {
        if (input[candidate + best] == input[position + best]) {
            int length = 0;
            while (length < limit && input[candidate + length] == input[position + length])
                ++length;
            if (length > best) {
                best = length;
                *distance = position - candidate;
                if (best == limit)
                    break;
            }
        }
        candidate = history->previous[candidate & (window_size - 1)];
    }
    return best >= 3 ? best : 0;
}

static size_t fixed_block(byte *output, size_t capacity, const byte *input, int size,
                          struct history *history, int attempts)
{
    struct writer writer = {output, capacity, 0, 0, 0};
    memset(history->head, -1, sizeof(history->head));
    write_bits(&writer, 3, 3); /* final block, fixed codes */
    for (int position = 0; position < size;) {
        int distance;
        int count = find_match(history, input, size, position, attempts, &distance);
        if (count) {
            write_match(&writer, count, distance);
        } else {
            write_fixed(&writer, input[position]);
            count = 1;
        }
        for (int end = position + count; position < end; ++position) {
            if (size - position >= 3) {
                unsigned index = bucket(input + position);
                history->previous[position & (window_size - 1)] = history->head[index];
                history->head[index] = position;
            }
        }
    }
    write_fixed(&writer, end_symbol);
    if (writer.bits)
        write_bits(&writer, 0, 8 - writer.bits);
    return writer.used;
}

/* Each stored block has a flag byte, a 16-bit length and its complement.
   Even empty input needs one final block. */
enum { stored_limit = 65535, stored_header = 5 };

static size_t stored_size(size_t size)
{
    size_t blocks = size ? (size + stored_limit - 1) / stored_limit : 1;
    return size + stored_header * blocks;
}

static void store_blocks(byte *output, const byte *input, size_t size)
{
    do {
        unsigned count = size < stored_limit ? size : stored_limit;
        *output++ = (byte)(size == count);
        *output++ = (byte)count;
        *output++ = (byte)(count >> 8);
        *output++ = (byte)~count;
        *output++ = (byte)((count ^ 0xffff) >> 8);
        if (count) {
            memcpy(output, input, count);
            input += count;
            output += count;
        }
        size -= count;
    } while (size);
}

enum { header_bytes = 2, container_bytes = header_bytes + 4 }; /* Adler-32 trailer */

long __stdcall zlib_pack_buffer(byte *destination, long *destination_size, const byte *source, long source_size,
                               long level, block_allocate allocate, block_free release, void *opaque)
{
    if (level == -1)
        level = 6;
    if (!destination_size || !destination || source_size < 0 || (!source && source_size) ||
        level < 0 || level > 9 || !!allocate != !!release)
        return invalid_stream;
    if (*destination_size < container_bytes)
        return short_buffer;

    size_t room = (size_t)*destination_size - container_bytes;
    size_t stored = stored_size(source_size);
    size_t used = stored;
    if (level) {
        struct history *history = allocate ? allocate(opaque, 1, sizeof(*history)) : malloc(sizeof(*history));
        if (!history)
            return no_memory;
        static const int attempts[] = {0, 4, 8, 16, 24, 32, 64, 96, 128, 256};
        size_t trial_room = room < stored ? room : stored;
        used = fixed_block(destination + header_bytes, trial_room, source, source_size, history, attempts[level]);
        if (release)
            release(opaque, history);
        else
            free(history);
    }
    if (stored <= used) {
        used = stored;
        if (used <= room)
            store_blocks(destination + header_bytes, source, source_size);
    }
    if (used > room)
        return short_buffer;
    /* The zlib header advertises a 32 KiB window and must divide by 31. */
    unsigned hint = level <= 1 ? 0 : level <= 5 ? 1 : level <= 6 ? 2 : 3;
    unsigned header = 0x7800 | (hint << 6);
    header += (31 - header % 31) % 31;
    destination[0] = (byte)(header >> 8);
    destination[1] = (byte)header;
    dword sum = zlib_output_checksum_update(1, source, source_size);
    for (unsigned i = 0; i < 4; ++i)
        destination[header_bytes + used + i] = (byte)(sum >> (24 - 8 * i));
    *destination_size = (long)(used + container_bytes);
    return block_ok;
}

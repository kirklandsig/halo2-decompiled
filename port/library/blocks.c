/* Decode deflate blocks into the game's stream. The game supplies the
   bit buffer and history window. Its table space holds our trees and
   the step to resume when either input or output runs out. */
#include "format.h"
#include <stddef.h>
#include <string.h>

/* Only the game owns the unused fields. Its setup and reset supply the table
   workspace, window, checksum callback and fresh mode on every new stream. */
struct s_block_state {
    long mode;
    dword sub[5];
    dword last;
    dword bit_count;
    dword bit_buffer;
    void *tables;
    byte *window;
    byte *window_end;
    byte *read;
    byte *write;
    block_checksum checksum_function;
    dword checksum;
};

struct s_inflate_stream {
    const byte *input;
    dword input_left;
    dword total_input;
    byte *output;
    dword output_size;
    dword total_output;
    const char *message;
    void *state;
    block_allocate allocate;
    block_free release;
    void *opaque;
    long content_kind;
    dword checksum;
    dword reserved;
};

typedef char check_block_size[sizeof(struct s_block_state) == 0x40 ? 1 : -1];
typedef char check_stream_size[sizeof(struct s_inflate_stream) == 0x38 ? 1 : -1];

/* Canonical Huffman codes in increasing order of width, then symbol.
   Count tells the decoder how many codes to try at each width. */
struct tree {
    unsigned short count[16];
    unsigned short symbol[288];
    unsigned depth;
};

enum step {
    header, stored_length, stored_complement, stored_bytes, dynamic_counts, code_lengths,
    alphabet, repeat_length, next_symbol, literal_byte, length_bits, distance_code,
    distance_bits, copy_match, done, bad
};

struct reader {
    enum step step;
    unsigned history; /* valid bytes behind the write position */
    unsigned literal_count, distance_count, width_count, index;
    unsigned length, distance, extra, value;
    byte widths[288 + 32];
    struct tree literals, distances, width_codes;
};

typedef char check_table_space[sizeof(struct reader) <= 8 * 1440 ? 1 : -1];

/* Fetch only bytes needed by the current field. The game reads the trailer. */
static int fill_bits(struct s_block_state *block, struct s_inflate_stream *stream, unsigned width)
{
    while (block->bit_count < width) {
        if (!stream->input_left)
            return 0;
        block->bit_buffer |= (dword)*stream->input++ << block->bit_count;
        block->bit_count += 8;
        --stream->input_left;
        ++stream->total_input;
    }
    return 1;
}

static unsigned take_bits(struct s_block_state *block, unsigned width)
{
    unsigned value = block->bit_buffer & ((1u << width) - 1);
    block->bit_buffer >>= width;
    block->bit_count -= width;
    return value;
}

static int make_tree(struct tree *tree, const byte *width, unsigned count, int allow_single)
{
    unsigned next[16] = {0};
    int unused = 1;
    memset(tree->count, 0, sizeof(tree->count));
    tree->depth = 0;
    for (unsigned i = 0; i < count; ++i)
        if (width[i]) {
            ++tree->count[width[i]];
            if (tree->depth < width[i])
                tree->depth = width[i];
        }
    for (unsigned bits = 1; bits <= tree->depth; ++bits) {
        unused = 2 * unused - tree->count[bits];
        if (unused < 0)
            return 0;
        next[bits] = next[bits - 1] + tree->count[bits - 1];
    }
    for (unsigned i = 0; i < count; ++i)
        if (width[i])
            tree->symbol[next[width[i]]++] = i;
    return unused == 0 || (allow_single && tree->depth <= 1);
}

enum { need_input = -1, invalid_code = -2 };

/* Look ahead without consuming a partial code. On the next call we
   can start at the root again with the same bits. */
static int read_symbol(struct s_block_state *block, struct s_inflate_stream *stream, const struct tree *tree)
{
    unsigned code = 0, first = 0, index = 0;
    for (unsigned bits = 1; bits <= tree->depth; ++bits) {
        if (!fill_bits(block, stream, bits))
            return need_input;
        code = 2 * code + ((block->bit_buffer >> (bits - 1)) & 1);
        if (code - first < tree->count[bits]) {
            take_bits(block, bits);
            return tree->symbol[index + code - first];
        }
        index += tree->count[bits];
        first = 2 * (first + tree->count[bits]);
    }
    return invalid_code;
}

static void fixed_trees(struct reader *reader)
{
    memset(reader->widths, 8, 144);
    memset(reader->widths + 144, 9, 112);
    memset(reader->widths + 256, 7, 24);
    memset(reader->widths + 280, 8, 8);
    make_tree(&reader->literals, reader->widths, 288, 0);
    memset(reader->widths, 5, 32);
    make_tree(&reader->distances, reader->widths, 32, 0);
}

static void emit(struct s_block_state *block, struct s_inflate_stream *stream,
                 struct reader *reader, byte value)
{
    *stream->output++ = value;
    --stream->output_size;
    ++stream->total_output;
    *block->write++ = value;
    if (block->write == block->window_end)
        block->write = block->window;
    block->read = block->write;
    if (reader->history < (unsigned)(block->window_end - block->window))
        ++reader->history;
}

static void end_block(struct reader *reader, struct s_block_state *block)
{
    reader->step = block->last ? done : header;
    if (block->last) {
        block->bit_buffer = 0;
        block->bit_count = 0;
    }
}

/* Stored lengths begin on a byte boundary. The length and its bitwise
   complement can arrive in separate buffers. */
static int read_stored(struct reader *reader, struct s_block_state *block, struct s_inflate_stream *stream)
{
    if (reader->step == stored_length) {
        if (!fill_bits(block, stream, 16))
            return 0;
        reader->length = take_bits(block, 16);
        reader->step = stored_complement;
    }
    if (reader->step == stored_complement) {
        if (!fill_bits(block, stream, 16))
            return 0;
        if ((take_bits(block, 16) ^ reader->length) != 0xffff)
            return invalid_block;
        reader->step = stored_bytes;
    }
    while (reader->length) {
        if (!stream->input_left || !stream->output_size)
            return 0;
        /* Stop at the next buffer end or history wrap. */
        unsigned window = block->window_end - block->window;
        unsigned count = block->window_end - block->write;
        if (count > reader->length)
            count = reader->length;
        if (count > stream->input_left)
            count = stream->input_left;
        if (count > stream->output_size)
            count = stream->output_size;
        /* Keep the order of the two writes if buffers overlap. */
        const byte *from = stream->input;
        byte *to = stream->output, *history = block->write;
        for (unsigned i = 0; i < count; ++i) {
            byte value = from[i];
            to[i] = value;
            history[i] = value;
        }
        stream->input += count;
        stream->input_left -= count;
        stream->total_input += count;
        stream->output += count;
        stream->output_size -= count;
        stream->total_output += count;
        block->write += count;
        if (block->write == block->window_end)
            block->write = block->window;
        block->read = block->write;
        reader->history += count < window - reader->history ? count : window - reader->history;
        reader->length -= count;
    }
    end_block(reader, block);
    return 1;
}

/* Dynamic blocks describe two alphabets with a third, smaller one.
   Its symbols 16 to 18 repeat the previous width or a run of zeros. */
static int read_trees(struct reader *reader, struct s_block_state *block, struct s_inflate_stream *stream)
{
    static const byte order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    if (reader->step == dynamic_counts) {
        if (!fill_bits(block, stream, 14))
            return 0;
        reader->literal_count = first_length + take_bits(block, 5);
        reader->distance_count = 1 + take_bits(block, 5);
        reader->width_count = 4 + take_bits(block, 4);
        if (reader->literal_count > last_length + 1)
            return invalid_block;
        memset(reader->widths, 0, 19);
        reader->index = 0;
        reader->step = code_lengths;
    }
    if (reader->step == code_lengths) {
        while (reader->index < reader->width_count) {
            if (!fill_bits(block, stream, 3))
                return 0;
            reader->widths[order[reader->index++]] = take_bits(block, 3);
        }
        if (!make_tree(&reader->width_codes, reader->widths, 19, 0))
            return invalid_block;
        reader->index = 0;
        reader->step = alphabet;
    }
    while (reader->index < reader->literal_count + reader->distance_count) {
        if (reader->step == alphabet) {
            int symbol = read_symbol(block, stream, &reader->width_codes);
            if (symbol == need_input)
                return 0;
            if (symbol < 0 || (symbol == 16 && !reader->index))
                return invalid_block;
            if (symbol < 16) {
                reader->widths[reader->index++] = symbol;
                continue;
            }
            reader->value = symbol == 16 ? reader->widths[reader->index - 1] : 0;
            reader->length = symbol == 18 ? 11 : 3;
            reader->extra = symbol == 18 ? 7 : symbol == 17 ? 3 : 2;
            reader->step = repeat_length;
        }
        if (!fill_bits(block, stream, reader->extra))
            return 0;
        unsigned repeat = reader->length + take_bits(block, reader->extra);
        if (repeat > reader->literal_count + reader->distance_count - reader->index)
            return invalid_block;
        memset(reader->widths + reader->index, reader->value, repeat);
        reader->index += repeat;
        reader->step = alphabet;
    }
    if (!reader->widths[end_symbol] || !make_tree(&reader->literals, reader->widths, reader->literal_count, 1) ||
        !make_tree(&reader->distances, reader->widths + reader->literal_count, reader->distance_count, 1))
        return invalid_block;
    reader->step = next_symbol;
    return 1;
}

/* Both kinds of compressed block use the same literal and match loop. */
static int read_codes(struct reader *reader, struct s_block_state *block, struct s_inflate_stream *stream)
{
    for (;;) {
        int symbol;
        switch (reader->step) {
        case next_symbol:
            symbol = read_symbol(block, stream, &reader->literals);
            if (symbol == need_input)
                return 0;
            if (symbol < 0 || symbol > last_length)
                return invalid_block;
            if (symbol == end_symbol) {
                end_block(reader, block);
                return 1;
            } else if (symbol < end_symbol) {
                reader->value = symbol;
                reader->step = literal_byte;
            } else {
                reader->length = length_range[symbol - first_length].first;
                reader->extra = length_range[symbol - first_length].extra;
                reader->step = length_bits;
            }
            break;
        case literal_byte:
            if (!stream->output_size)
                return 0;
            emit(block, stream, reader, (byte)reader->value);
            reader->step = next_symbol;
            break;
        case length_bits:
            if (!fill_bits(block, stream, reader->extra))
                return 0;
            reader->length += take_bits(block, reader->extra);
            reader->step = distance_code;
            break;
        case distance_code:
            symbol = read_symbol(block, stream, &reader->distances);
            if (symbol == need_input)
                return 0;
            if (symbol < 0 || symbol >= distance_codes)
                return invalid_block;
            reader->distance = distance_range[symbol].first;
            reader->extra = distance_range[symbol].extra;
            reader->step = distance_bits;
            break;
        case distance_bits:
            if (!fill_bits(block, stream, reader->extra))
                return 0;
            reader->distance += take_bits(block, reader->extra);
            if (reader->distance > reader->history)
                return invalid_block;
            reader->step = copy_match;
            break;
        case copy_match:
            /* A match can copy bytes it just added to the window. */
            while (reader->length) {
                if (!stream->output_size)
                    return 0;
                unsigned behind = block->write - block->window;
                const byte *source = block->write;
                if (reader->distance > behind)
                    source = block->window_end - (reader->distance - behind);
                else
                    source -= reader->distance;
                emit(block, stream, reader, *source);
                --reader->length;
            }
            reader->step = next_symbol;
            break;
        default:
            return invalid_block;
        }
    }
}

/* Each reader returns 1 to continue, 0 to wait for a buffer or a
   negative stream result on error. Only the last block ends the stream. */
static int read_blocks(struct reader *reader, struct s_block_state *block, struct s_inflate_stream *stream)
{
    for (;;) {
        int result;
        switch (reader->step) {
        case header:
            if (!fill_bits(block, stream, 3))
                return 0;
            block->last = take_bits(block, 1);
            switch (take_bits(block, 2)) {
            case 0:
                take_bits(block, block->bit_count % 8);
                reader->step = stored_length;
                break;
            case 1:
                fixed_trees(reader);
                reader->step = next_symbol;
                break;
            case 2:
                reader->step = dynamic_counts;
                break;
            default:
                return invalid_block;
            }
            continue;
        case stored_length:
        case stored_complement:
        case stored_bytes:
            result = read_stored(reader, block, stream);
            break;
        case dynamic_counts:
        case code_lengths:
        case alphabet:
        case repeat_length:
            result = read_trees(reader, block, stream);
            break;
        case next_symbol:
        case literal_byte:
        case length_bits:
        case distance_code:
        case distance_bits:
        case copy_match:
            result = read_codes(reader, block, stream);
            break;
        case done:
            return stream_end;
        case bad:
            return invalid_block;
        }
        if (result <= 0)
            return result;
    }
}

long __stdcall zlib_block_decoder_run(struct s_block_state *, struct s_inflate_stream *, long)
    __asm__("?zlib_block_decoder_run@@Y" PORT_CC("G") "JPAUs_block_state@@PAUs_inflate_stream@@J@Z");
long __stdcall zlib_block_decoder_run(struct s_block_state *block, struct s_inflate_stream *stream, long result)
{
    if (!block || !stream || !block->tables || !block->window || block->window_end <= block->window ||
        (!stream->output && stream->output_size) || (!stream->input && stream->input_left))
        return invalid_stream;
    struct reader *reader = block->tables;
    if (!block->mode) {
        memset(reader, 0, sizeof(*reader));
        /* The game reset frees extra allocations in modes four through six.
           This reader keeps all of its state in the existing table allocation. */
        block->mode = 1;
        reader->step = header;
    }
    byte *start = stream->output;
    dword room = stream->output_size, available = stream->input_left;
    int status = read_blocks(reader, block, stream);
    if (room != stream->output_size && block->checksum_function)
        stream->checksum = block->checksum = block->checksum_function(block->checksum, start, room - stream->output_size);
    if (status == invalid_block) {
        stream->message = "invalid compressed block";
        reader->step = bad;
    }
    if (!status && available == stream->input_left && room == stream->output_size)
        return result;
    return status;
}

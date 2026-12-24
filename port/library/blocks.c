/* Read RFC 1951 blocks into the game stream, retaining state across short buffers. */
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
    unsigned history;
    unsigned lengths, distances, descriptors, index;
    unsigned length, distance, extra, value;
    byte widths[288 + 32];
    struct tree literals, offsets, codes;
};

typedef char check_table_space[sizeof(struct reader) <= 8 * 1440 ? 1 : -1];

/* Fetch only bytes needed by the current field. The game reads the trailer. */
static int fill(struct s_block_state *b, struct s_inflate_stream *s, unsigned width)
{
    while (b->bit_count < width) {
        if (!s->input_left)
            return 0;
        b->bit_buffer |= (dword)*s->input++ << b->bit_count;
        b->bit_count += 8;
        --s->input_left;
        ++s->total_input;
    }
    return 1;
}

static unsigned take(struct s_block_state *b, unsigned width)
{
    unsigned value = b->bit_buffer & ((1u << width) - 1);
    b->bit_buffer >>= width;
    b->bit_count -= width;
    return value;
}

static int make_tree(struct tree *tree, const byte *width, unsigned n, int allow_single)
{
    unsigned next[16] = {0};
    int unused = 1;
    memset(tree->count, 0, sizeof(tree->count));
    tree->depth = 0;
    for (unsigned i = 0; i < n; ++i)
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
    for (unsigned i = 0; i < n; ++i)
        if (width[i])
            tree->symbol[next[width[i]]++] = i;
    return unused == 0 || (allow_single && tree->depth <= 1);
}

enum { need_input = -1, invalid_code = -2 };

static int read_symbol(struct s_block_state *b, struct s_inflate_stream *s, const struct tree *tree)
{
    unsigned code = 0, first = 0, index = 0;
    for (unsigned bits = 1; bits <= tree->depth; ++bits) {
        if (!fill(b, s, bits))
            return need_input;
        code = 2 * code + ((b->bit_buffer >> (bits - 1)) & 1);
        if (code - first < tree->count[bits]) {
            take(b, bits);
            return tree->symbol[index + code - first];
        }
        index += tree->count[bits];
        first = 2 * (first + tree->count[bits]);
    }
    return invalid_code;
}

static void fixed_trees(struct reader *r)
{
    memset(r->widths, 8, 144);
    memset(r->widths + 144, 9, 112);
    memset(r->widths + 256, 7, 24);
    memset(r->widths + 280, 8, 8);
    make_tree(&r->literals, r->widths, 288, 0);
    memset(r->widths, 5, 32);
    make_tree(&r->offsets, r->widths, 32, 0);
}

static void emit(struct s_block_state *b, struct s_inflate_stream *s, struct reader *r, byte value)
{
    *s->output++ = value;
    --s->output_size;
    ++s->total_output;
    *b->write++ = value;
    if (b->write == b->window_end)
        b->write = b->window;
    b->read = b->write;
    if (r->history < (unsigned)(b->window_end - b->window))
        ++r->history;
}

static void end_block(struct reader *r, struct s_block_state *b)
{
    r->step = b->last ? done : header;
    if (b->last) {
        b->bit_buffer = 0;
        b->bit_count = 0;
    }
}

static int read_blocks(struct reader *r, struct s_block_state *b, struct s_inflate_stream *s)
{
    static const byte order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    for (;;) {
        unsigned n;
        int symbol;
        switch (r->step) {
        case header:
            if (!fill(b, s, 3))
                return 0;
            b->last = take(b, 1);
            switch (take(b, 2)) {
            case 0:
                take(b, b->bit_count % 8);
                r->step = stored_length;
                break;
            case 1:
                fixed_trees(r);
                r->step = next_symbol;
                break;
            case 2:
                r->step = dynamic_counts;
                break;
            default:
                return -3;
            }
            break;
        case stored_length:
            if (!fill(b, s, 16))
                return 0;
            r->length = take(b, 16);
            r->step = stored_complement;
            break;
        case stored_complement:
            if (!fill(b, s, 16))
                return 0;
            if ((take(b, 16) ^ r->length) != 0xffff)
                return -3;
            r->step = stored_bytes;
            break;
        case stored_bytes:
            while (r->length) {
                if (!s->input_left || !s->output_size)
                    return 0;
                /* Stored bytes are already aligned. Stop each copy at
                   the next buffer end or history wrap. */
                unsigned window = b->window_end - b->window;
                n = b->window_end - b->write;
                if (n > r->length)
                    n = r->length;
                if (n > s->input_left)
                    n = s->input_left;
                if (n > s->output_size)
                    n = s->output_size;
                /* Keep the order of the two writes if buffers overlap. */
                const byte *from = s->input;
                byte *to = s->output, *history = b->write;
                for (unsigned i = 0; i < n; ++i) {
                    byte value = from[i];
                    to[i] = value;
                    history[i] = value;
                }
                s->input += n;
                s->input_left -= n;
                s->total_input += n;
                s->output += n;
                s->output_size -= n;
                s->total_output += n;
                b->write += n;
                if (b->write == b->window_end)
                    b->write = b->window;
                b->read = b->write;
                r->history += n < window - r->history ? n : window - r->history;
                r->length -= n;
            }
            end_block(r, b);
            break;
        case dynamic_counts:
            if (!fill(b, s, 14))
                return 0;
            r->lengths = 257 + take(b, 5);
            r->distances = 1 + take(b, 5);
            r->descriptors = 4 + take(b, 4);
            if (r->lengths > 286)
                return -3;
            memset(r->widths, 0, 19);
            r->index = 0;
            r->step = code_lengths;
            break;
        case code_lengths:
            while (r->index < r->descriptors) {
                if (!fill(b, s, 3))
                    return 0;
                r->widths[order[r->index++]] = take(b, 3);
            }
            if (!make_tree(&r->codes, r->widths, 19, 0))
                return -3;
            r->index = 0;
            r->step = alphabet;
            break;
        case alphabet:
            if (r->index == r->lengths + r->distances) {
                if (!r->widths[256] || !make_tree(&r->literals, r->widths, r->lengths, 1) ||
                    !make_tree(&r->offsets, r->widths + r->lengths, r->distances, 1))
                    return -3;
                r->step = next_symbol;
                break;
            }
            symbol = read_symbol(b, s, &r->codes);
            if (symbol == need_input)
                return 0;
            if (symbol < 0 || (symbol == 16 && !r->index))
                return -3;
            if (symbol < 16) {
                r->widths[r->index++] = symbol;
                break;
            }
            r->value = symbol == 16 ? r->widths[r->index - 1] : 0;
            r->length = symbol == 18 ? 11 : 3;
            r->extra = symbol == 18 ? 7 : symbol == 17 ? 3 : 2;
            r->step = repeat_length;
            break;
        case repeat_length:
            if (!fill(b, s, r->extra))
                return 0;
            n = r->length + take(b, r->extra);
            if (n > r->lengths + r->distances - r->index)
                return -3;
            memset(r->widths + r->index, r->value, n);
            r->index += n;
            r->step = alphabet;
            break;
        case next_symbol:
            symbol = read_symbol(b, s, &r->literals);
            if (symbol == need_input)
                return 0;
            if (symbol < 0 || symbol > 285)
                return -3;
            if (symbol == 256) {
                end_block(r, b);
            } else if (symbol < 256) {
                r->value = symbol;
                r->step = literal_byte;
            } else {
                r->length = length_range[symbol - 257].first;
                r->extra = length_range[symbol - 257].extra;
                r->step = length_bits;
            }
            break;
        case literal_byte:
            if (!s->output_size)
                return 0;
            emit(b, s, r, (byte)r->value);
            r->step = next_symbol;
            break;
        case length_bits:
            if (!fill(b, s, r->extra))
                return 0;
            r->length += take(b, r->extra);
            r->step = distance_code;
            break;
        case distance_code:
            symbol = read_symbol(b, s, &r->offsets);
            if (symbol == need_input)
                return 0;
            if (symbol < 0 || symbol >= 30)
                return -3;
            r->distance = distance_range[symbol].first;
            r->extra = distance_range[symbol].extra;
            r->step = distance_bits;
            break;
        case distance_bits:
            if (!fill(b, s, r->extra))
                return 0;
            r->distance += take(b, r->extra);
            if (r->distance > r->history)
                return -3;
            r->step = copy_match;
            break;
        case copy_match:
            while (r->length) {
                if (!s->output_size)
                    return 0;
                unsigned behind = b->write - b->window;
                const byte *end = b->write;
                if (r->distance > behind)
                    end = b->window_end - (r->distance - behind);
                else
                    end -= r->distance;
                emit(b, s, r, *end);
                --r->length;
            }
            r->step = next_symbol;
            break;
        case done:
            return 1;
        case bad:
            return -3;
        }
    }
}

long __stdcall zlib_block_decoder_run(struct s_block_state *, struct s_inflate_stream *, long)
    __asm__("?zlib_block_decoder_run@@Y" PORT_CC("G") "JPAUs_block_state@@PAUs_inflate_stream@@J@Z");
long __stdcall zlib_block_decoder_run(struct s_block_state *b, struct s_inflate_stream *s, long result)
{
    if (!b || !s || !b->tables || !b->window || b->window_end <= b->window ||
        (!s->output && s->output_size) || (!s->input && s->input_left))
        return -2;
    struct reader *r = b->tables;
    if (!b->mode) {
        memset(r, 0, sizeof(*r));
        /* The game reset frees extra allocations in modes four through six.
           This reader keeps all of its state in the existing table allocation. */
        b->mode = 1;
        r->step = header;
    }
    byte *start = s->output;
    dword room = s->output_size, available = s->input_left;
    int status = read_blocks(r, b, s);
    if (room != s->output_size && b->checksum_function)
        s->checksum = b->checksum = b->checksum_function(b->checksum, start, room - s->output_size);
    if (status == -3) {
        s->message = "invalid compressed block";
        r->step = bad;
    }
    if (!status && available == s->input_left && room == s->output_size)
        return result;
    return status;
}

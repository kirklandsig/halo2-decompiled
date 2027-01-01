/* Unpacks deflate blocks (RFC 1951) into the game's stream.
   zlib_block_decoder_run resumes when the game supplies more input or output
   space. Between calls, the block state keeps unread bits and a window of
   up to 32 KB of output. The game's table space holds struct reader, which
   records the next step and the Huffman trees. */
#include "format.h"
#include <string.h>

/* The layout of the game's two records (include/base/zlib_inflate_streams.h).
   The game allocates the tables and window when it creates the decoder.
   Raw streams have no checksum callback. A reset puts mode back to block_fresh. */
struct s_block_state {
	long mode;
	dword unused[5]; /* the original decoder's */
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
	dword output_left;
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

/* The game's reset frees memory that its own decoder has in modes 4 to 6.
   This one has none: everything lies in the tables' space. */
enum { block_fresh = 0, block_started = 1 };

/* Size the tables for all fixed codes, including the reserved symbols (see fixed_trees). */
enum { fixed_literal_codes = 288, fixed_distance_codes = 32, max_code_bits = 15 };

/* Codes of equal width have consecutive values in symbol order.
   count gives the number of codes of each width. symbol lists their symbols
   from shortest code to longest. depth is the longest code's width. */
struct tree {
	unsigned short count[max_code_bits + 1];
	unsigned short symbol[fixed_literal_codes];
	unsigned depth;
};

/* What comes next in the input, or what is left to do with it. */
enum step {
	header, stored_length, stored_complement, stored_bytes, dynamic_counts, code_lengths,
	alphabet, repeat_length, next_symbol, literal_byte, length_bits, distance_code,
	distance_bits, copy_match, done, bad
};

struct reader {
	enum step step;
	unsigned history; /* how many bytes of the window are written */
	unsigned literal_count, distance_count, width_count, index;
	unsigned length, distance, extra, value;
	byte widths[fixed_literal_codes + fixed_distance_codes];
	struct tree literals, distances, width_codes;
};

/* zlib_block_decoder_create in zlib_inflate_streams.cpp allocates this table. */
enum { inflate_table_entry_size = 8, inflate_table_capacity = 1440 };
typedef char check_table_space[sizeof(struct reader) <= inflate_table_entry_size * inflate_table_capacity ? 1 : -1];

/* Reads input until the bit buffer holds width bits. Returns 1, or 0 if the
   input runs out first. It takes just enough bytes for the current field,
   because what follows the last block is the game's to read. */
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

/* Builds the tree and returns 1 if the codes fill it exactly.
   With allow_single, an empty tree or a single one-bit code also passes. */
static int make_tree(struct tree *tree, const byte *width, unsigned count, int allow_single)
{
	unsigned next[max_code_bits + 1] = {0};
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
		/* Each unused prefix has two possible extensions by one bit. */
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

/* Returns a symbol, need_input for an incomplete code, or invalid_code.
   Only a complete, valid code consumes bits. At each width, first is the
   smallest code and index is its position in the symbol table. */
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

/* Builds the trees of a block with fixed codes from the widths in RFC 1951
   (3.2.6). There are 288 codes for literals and lengths and 32 for distances.
   The last two of each have no meaning, and read_codes rejects them. */
static void fixed_trees(struct reader *reader)
{
	memset(reader->widths, 8, 144);
	memset(reader->widths + 144, 9, 112);
	memset(reader->widths + 256, 7, 24);
	memset(reader->widths + 280, 8, 8);
	make_tree(&reader->literals, reader->widths, fixed_literal_codes, 0);
	memset(reader->widths, 5, fixed_distance_codes);
	make_tree(&reader->distances, reader->widths, fixed_distance_codes, 0);
}

/* Account for bytes just written to the output and window, at most up to the window's end. */
static inline void advance_output(struct s_block_state *block, struct s_inflate_stream *stream,
	struct reader *reader, unsigned count)
{
	unsigned window = block->window_end - block->window;
	stream->output += count;
	stream->output_left -= count;
	stream->total_output += count;
	block->write += count;
	if (block->write == block->window_end)
		block->write = block->window;
	block->read = block->write;
	reader->history += count;
	if (reader->history > window)
		reader->history = window;
}

/* One byte, to the output and to the window. */
static void emit(struct s_block_state *block, struct s_inflate_stream *stream,
	struct reader *reader, byte value)
{
	*stream->output = value;
	*block->write = value;
	advance_output(block, stream, reader, 1);
}

/* Sets the step that follows a block: the next block's header, or done after
   the last block. Discard any padding bits after the last block. Between
   blocks, keep the remaining bits for the next header. */
static void end_block(struct reader *reader, struct s_block_state *block)
{
	reader->step = block->last ? done : header;
	if (block->last) {
		block->bit_buffer = 0;
		block->bit_count = 0;
	}
}

/* Checks a stored block's length against its complement and copies the bytes to the output and history window.
   This reader and the next two return 1 at the end of their part, 0 when they need more input or room,
   or invalid_block for bad input. */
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
		if (!stream->input_left || !stream->output_left)
			return 0;
		/* as far as the input, the output and the window's end allow */
		unsigned count = block->window_end - block->write;
		if (count > reader->length)
			count = reader->length;
		if (count > stream->input_left)
			count = stream->input_left;
		if (count > stream->output_left)
			count = stream->output_left;
		/* byte by byte, as the input and the output may overlap */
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
		advance_output(block, stream, reader, count);
		reader->length -= count;
	}
	end_block(reader, block);
	return 1;
}

/* Builds the literal and distance trees from a dynamic block's header.
   A third tree decodes their code widths. Symbols 0 through 15 give a
   width directly. Symbol 16 repeats the previous width 3 to 6 times.
   Symbol 17 supplies 3 to 10 zeros and symbol 18 supplies 11 to 138 zeros. */
static int read_trees(struct reader *reader, struct s_block_state *block, struct s_inflate_stream *stream)
{
	enum { repeat_width = 16, short_zero_run = 17, long_zero_run = 18 };
	static const byte order[] = {
		repeat_width, short_zero_run, long_zero_run, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
	};
	if (reader->step == dynamic_counts) {
		if (!fill_bits(block, stream, 14))
			return 0;
		reader->literal_count = first_length + take_bits(block, 5);
		reader->distance_count = 1 + take_bits(block, 5);
		reader->width_count = 4 + take_bits(block, 4);
		if (reader->literal_count > last_length + 1)
			return invalid_block;
		memset(reader->widths, 0, sizeof(order));
		reader->index = 0;
		reader->step = code_lengths;
	}
	if (reader->step == code_lengths) {
		while (reader->index < reader->width_count) {
			if (!fill_bits(block, stream, 3))
				return 0;
			reader->widths[order[reader->index++]] = take_bits(block, 3);
		}
		if (!make_tree(&reader->width_codes, reader->widths, sizeof(order), 0))
			return invalid_block;
		reader->index = 0;
		reader->step = alphabet;
	}
	while (reader->index < reader->literal_count + reader->distance_count) {
		if (reader->step == alphabet) {
			int symbol = read_symbol(block, stream, &reader->width_codes);
			if (symbol == need_input)
				return 0;
			if (symbol < 0 || (symbol == repeat_width && !reader->index))
				return invalid_block;
			if (symbol < repeat_width) {
				reader->widths[reader->index++] = symbol;
				continue;
			}
			reader->value = symbol == repeat_width ? reader->widths[reader->index - 1] : 0;
			reader->length = symbol == long_zero_run ? 11 : 3;
			reader->extra = symbol == long_zero_run ? 7 : symbol == short_zero_run ? 3 : 2;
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

/* The bytes and matches of a block, with fixed codes or its own. */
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
			if (!stream->output_left)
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
			/* A match longer than its distance copies bytes that it has just written. */
			while (reader->length) {
				if (!stream->output_left)
					return 0;
				unsigned write_offset = block->write - block->window;
				const byte *source = block->write;
				if (reader->distance > write_offset)
					source = block->window_end - (reader->distance - write_offset);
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

/* Block after block: stream_end after the last one, 0 when input or room runs
   out, or invalid_block. */
static int read_blocks(struct reader *reader, struct s_block_state *block, struct s_inflate_stream *stream)
{
	enum { block_type_stored = 0, block_type_fixed = 1, block_type_dynamic = 2 };
	for (;;) {
		int result;
		switch (reader->step) {
		case header:
			if (!fill_bits(block, stream, 3))
				return 0;
			block->last = take_bits(block, 1);
			switch (take_bits(block, 2)) {
			case block_type_stored:
				take_bits(block, block->bit_count % 8); /* the length begins with a new byte */
				reader->step = stored_length;
				break;
			case block_type_fixed:
				fixed_trees(reader);
				reader->step = next_symbol;
				break;
			case block_type_dynamic:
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

/* Decode until the last block, an error, or a pause for input or output space.
   Return stream_end after the last block, invalid_block for damaged data and
   invalid_stream if the tables, the window or a needed buffer is missing.
   On a pause, return 0 if any bytes were read or written, otherwise result.
   The caller supplies result to account for work it did before this call. */
long __stdcall zlib_block_decoder_run(struct s_block_state *, struct s_inflate_stream *, long)
	__asm__("?zlib_block_decoder_run@@Y" PORT_CC("G") "JPAUs_block_state@@PAUs_inflate_stream@@J@Z");
long __stdcall zlib_block_decoder_run(struct s_block_state *block, struct s_inflate_stream *stream, long result)
{
	if (!block || !stream || !block->tables || !block->window || block->window_end <= block->window ||
		(!stream->output && stream->output_left) || (!stream->input && stream->input_left))
		return invalid_stream;
	struct reader *reader = block->tables;
	if (block->mode == block_fresh) {
		memset(reader, 0, sizeof(*reader));
		block->mode = block_started;
		reader->step = header;
	}
	byte *start = stream->output;
	dword room = stream->output_left, available = stream->input_left;
	int status = read_blocks(reader, block, stream);
	if (room != stream->output_left && block->checksum_function)
		stream->checksum = block->checksum =
			block->checksum_function(block->checksum, start, room - stream->output_left);
	if (status == invalid_block) {
		stream->message = "invalid compressed block";
		reader->step = bad;
	}
	if (!status && available == stream->input_left && room == stream->output_left)
		return result;
	return status;
}

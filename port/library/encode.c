/* Packs a buffer into a zlib stream (RFC 1950) for the game's uploads and for
   the state of a game. It writes one deflate block with the fixed Huffman codes,
   and stored blocks in its place where those take no more bytes. */
#include "format.h"
#include <stdlib.h>
#include <string.h>

enum { window_size = 32768, bucket_count = 16384, longest_match = 258 };

/* Where three bytes stood before. head: the newest place of each bucket;
   previous: from a place to the one before it in its bucket. A place further
   back than the window has been written over and is not followed. */
struct history {
	int head[bucket_count];
	int previous[window_size];
};

/* Bits on their way into bytes. used counts on when the output is full, which
   tells how much room the whole block would take. */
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

/* The fixed code of a byte, a length or the end (RFC 1951, 3.2.6). */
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

/* The last range that begins at VALUE or below. */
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

/* The bucket of the three bytes at P. */
static unsigned bucket(const byte *p)
{
	return ((p[0] * 251u + p[1]) * 251u + p[2]) & (bucket_count - 1);
}

/* The longest match for the bytes at POSITION among the newest ATTEMPTS places,
   the nearest of equal ones, or 0: the shortest is three bytes. */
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

/* The whole input as one block. Returns the bytes it takes, also where that is more than CAPACITY. */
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

/* A stored block: a byte that says whether it is the last, the length in 16
   bits, the same with every bit flipped, the bytes. An empty input takes
   one such block too. */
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

/* Two bytes stand before the blocks and the checksum's four behind them. */
enum { header_bytes = 2, checksum_bytes = 4, container_bytes = header_bytes + checksum_bytes };

/* Packs SOURCE and puts the packed size into destination_size, which holds the
   room in DESTINATION before. A failure leaves the size as it was. LEVEL: 0
   stores, 1 to 9 look longer and longer for matches, -1 is 6. The two callbacks
   lend memory for the search; without them it comes from the host. */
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
		static const int attempts[] = {0, 4, 8, 16, 24, 32, 64, 96, 128, 256}; /* by level */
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
	/* The first byte says deflate with a window of 32 KB, the second how hard
	   the writer tried. Both as one number must divide by 31. */
	unsigned hint = level <= 1 ? 0 : level <= 5 ? 1 : level <= 6 ? 2 : 3;
	unsigned header = 0x7800 | (hint << 6);
	header += (31 - header % 31) % 31;
	destination[0] = (byte)(header >> 8);
	destination[1] = (byte)header;
	dword sum = zlib_output_checksum_update(1, source, source_size);
	for (unsigned i = 0; i < checksum_bytes; ++i)
		destination[header_bytes + used + i] = (byte)(sum >> (24 - 8 * i));
	*destination_size = (long)(used + container_bytes);
	return block_ok;
}

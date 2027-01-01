/* Tests the port's block reader, writer and checksum with the game's stream code.
   Start with main for the test cases. The tests unpack what the writer produces,
   check hand-built streams and checksums, and try damaged, truncated and
   byte-at-a-time input. search_depth checks whether a deeper search finds
   an older match that makes the packed stream smaller. */
#include "zlib_inflate_streams.h"
#include "loop_allocator_zlib.h"
#include <string.h>
#include "checks.h"

dword __stdcall zlib_output_checksum_update(dword checksum, const byte *buffer, dword size);
long zlib_inflate_stream_initialize(s_inflate_stream *stream, long window_log, const char *version, long stream_size);
long zlib_inflate_stream_reset(s_inflate_stream *stream);
long zlib_inflate_stream_free(s_inflate_stream *stream);

// More than one stored block (65,535 bytes) and more than two windows (32 KB).
static byte source[70001], decoded[sizeof(source) + 1], wire[sizeof(source) + 128];
enum { header_bytes = 2, checksum_bytes = 4, container_bytes = header_bytes + checksum_bytes };
enum { deflate_32k_window = 0x78, preset_dictionary = 0x20, header_divisor = 31 };
enum { stored_limit = 65535, stored_header = 5 };
// The low bit marks the last block. The next two give its type.
enum { block_header_mask = 7, nonfinal_stored = 0, final_stored = 1, final_fixed = 3, final_reserved = 7 };

static const byte abc[] = {65, 66, 67};
// The same three bytes as a whole stream: two header bytes, a final stored block with
// the length 3 and its complement, and a checksum of the sums 397 and 199.
static const byte stored_abc[] = {deflate_32k_window, 0x01, final_stored, 3, 0, 0xfc, 0xff, 65, 66, 67, 1, 0x8d, 0, 0xc7};

// Match the game's packing and unpacking pools.
static byte game_pool[0x4b000] __attribute__((aligned(16)));
static byte read_pool[0x10000] __attribute__((aligned(16)));

static void sums()
{
	CHECK("initial sum", zlib_output_checksum_update(0, 0, 0) == 1);
	CHECK("empty span keeps seed", zlib_output_checksum_update(0x00080004, abc, 0) == 0x00080004);
	// The first sums are 66, 132, 199. Their running totals are 66, 198, 397.
	CHECK("first byte sum", zlib_output_checksum_update(1, abc, 1) == (66ul << 16 | 66));
	CHECK("three byte sum", zlib_output_checksum_update(1, abc, 3) == (397ul << 16 | 199));
	CHECK("resume a sum", zlib_output_checksum_update(198ul << 16 | 132, abc + 2, 1) == (397ul << 16 | 199));
	// For p = 65521 bytes of 255 the terms p and 255*p*(p+1)/2 both vanish
	// modulo p. One further byte then makes both sums 256.
	memset(source, 255, 65522);
	CHECK("both sums wrap", zlib_output_checksum_update(1, source, 65522) == (256ul << 16 | 256));
}

// Fill the pool so unwritten bytes stand out, then set it up as the game does.
static s_loop_allocator *initialize_pool(byte *storage, long size, byte fill)
{
	memset(storage, fill, size);
	s_loop_allocator *pool = (s_loop_allocator *)storage;
	loop_allocator_initialize(pool, size - k_loop_allocator_overhead, "test", 0);
	pool->disables_compaction = pool->reuses_gaps = true;
	return pool;
}

static void round_trip(int level)
{
	// Pack bytes that repeat every 29, with the game's pool for the workspace.
	s_loop_allocator *pool = initialize_pool(game_pool, sizeof(game_pool), 0x5c);
	for (unsigned i = 0; i < sizeof(source); ++i)
		source[i] = (byte)((i % 29) * 9);
	memset(wire, 0xa5, sizeof(wire));
	long used = sizeof(wire);
	long status = zlib_pack_buffer(wire, &used, source, sizeof(source), level,
		loop_allocator_zalloc, loop_allocator_zfree, &pool);
	CHECK("game pool encoder success", status == 0);
	CHECK("match coding reduces a repeated network block", used > container_bytes && used < (long)sizeof(source) / 10);
	CHECK("level hint and header check", wire[0] == deflate_32k_window && (wire[1] >> 6) == (level == 3 ? 1 : 3) &&
		(256 * wire[0] + wire[1]) % header_divisor == 0 && !(wire[1] & preset_dictionary));
	CHECK("fixed code block", (wire[header_bytes] & block_header_mask) == final_fixed);
	CHECK("encoder returned its workspace", pool->free == pool->size && !pool->first && !pool->last);
	if (status || used < container_bytes || used >= (long)sizeof(wire))
		return;
	CHECK("wire tail intact", wire[used] == 0xa5);

	// Unpack them as the game does.
	memset(decoded, 0xa5, sizeof(decoded));
	long length = sizeof(source);
	s_loop_allocator *reader_pool = initialize_pool(read_pool, sizeof(read_pool), 0xc5);
	status = zlib_unpack_buffer(decoded, &length, wire, used,
		loop_allocator_zalloc, loop_allocator_zfree, &reader_pool);
	CHECK("game decoder success", status == 0 && length == (long)sizeof(source));
	CHECK("decoded bytes and guard", !memcmp(source, decoded, sizeof(source)) && decoded[length] == 0xa5);
	CHECK("decoder returned its smaller workspace",
		reader_pool->free == reader_pool->size && !reader_pool->first && !reader_pool->last);

	// Just enough room, a wrong checksum, and a byte too little room.
	static byte original[sizeof(wire)];
	memcpy(original, wire, sizeof(wire)); // A constant size is copied in place.
	memset(wire, 0xa5, used);
	long exact = used;
	CHECK("exact output capacity",
		zlib_pack_buffer(wire, &exact, source, sizeof(source), level, 0, 0, 0) == 0 && exact == used &&
		!memcmp(original, wire, used) && wire[used] == 0xa5);
	wire[used - 1] ^= 1;
	length = sizeof(source);
	CHECK("game rejects changed trailer", zlib_unpack_buffer(decoded, &length, wire, used, 0, 0, 0) == _zlib_data_error);
	long short_room = used - 1;
	wire[short_room] = 0x5a;
	CHECK("one byte short", zlib_pack_buffer(wire, &short_room, source, sizeof(source), level,
		loop_allocator_zalloc, loop_allocator_zfree, &pool) == _zlib_buffer_error);
	CHECK("short buffer keeps length and guard", short_room == used - 1 && wire[short_room] == 0x5a);
	CHECK("short buffer releases workspace", pool->free == pool->size);
}

static const byte empty_stream[] = {deflate_32k_window, 0x01, final_fixed, 0, 0, 0, 0, 1};

// Literal widths 4 on symbols 64 through 71, width 2 on 256 and 257,
// and one distance of width 1. Repeats 16, 17 and 18 describe the trees.
// A literal A followed by length 3 at distance 1 makes four As.
// The first sums 66, 131, 196, 261 add to 654.
static const byte dynamic_stream[] = {deflate_32k_window, 0x01, 0x0d, 0xc0, 0xb7, 0x01, 0x00, 0x00, 0x0c, 0x80,
	0xa0, 0xd7, 0xd2, 0xf3, 0xff, 0x3b, 0x9b, 0x92, 0x02, 0x02, 0x8e, 0x01, 0x05};

// Callbacks that give no memory and count their calls.
static void *__stdcall refuse(void *opaque, long count, long size)
{
	if (opaque && count > 0 && size > 0)
		++*(long *)opaque;
	return 0;
}
static void __stdcall count_release(void *opaque, void *)
{
	++*(long *)opaque;
}

static void examples()
{
	// Whole streams.
	long length = 0;
	CHECK("manual empty stream",
		zlib_unpack_buffer(decoded, &length, empty_stream, sizeof(empty_stream), 0, 0, 0) == 0 && !length);
	length = sizeof(wire);
	CHECK("encode empty input", zlib_pack_buffer(wire, &length, 0, 0, 1, 0, 0, 0) == 0 &&
		length == sizeof(empty_stream) && !memcmp(wire, empty_stream, length));
	length = sizeof(wire);
	CHECK("manual entire stored container", zlib_pack_buffer(wire, &length, abc, 3, 0, 0, 0, 0) == 0 &&
		length == sizeof(stored_abc) && !memcmp(wire, stored_abc, length));
	long room = 3;
	CHECK("manual stored decode",
		zlib_unpack_buffer(decoded, &room, stored_abc, sizeof(stored_abc), 0, 0, 0) == 0 &&
		room == 3 && !memcmp(abc, decoded, 3));
	room = 4;
	CHECK("manual dynamic container",
		zlib_unpack_buffer(decoded, &room, dynamic_stream, sizeof(dynamic_stream), 0, 0, 0) == 0 &&
		room == 4 && !memcmp(decoded, "AAAA", 4));

	// Too little room, streams that end early, and damaged ones.
	room = 3;
	decoded[3] = 0xa5;
	CHECK("decoder short output",
		zlib_unpack_buffer(decoded, &room, dynamic_stream, sizeof(dynamic_stream), 0, 0, 0) == _zlib_buffer_error &&
		decoded[3] == 0xa5);
	room = 4;
	bool truncated = true;
	for (unsigned n = 0; n < sizeof(dynamic_stream); ++n)
		truncated &= zlib_unpack_buffer(decoded, &room, dynamic_stream, n, 0, 0, 0) == _zlib_buffer_error;
	CHECK("every truncated prefix", truncated);
	memcpy(wire, stored_abc, sizeof(stored_abc));
	wire[header_bytes + 3] ^= 1;
	CHECK("bad stored length", zlib_unpack_buffer(decoded, &room, wire, sizeof(stored_abc), 0, 0, 0) == _zlib_data_error);
	wire[header_bytes] = final_reserved;
	CHECK("reserved block", zlib_unpack_buffer(decoded, &room, wire, sizeof(stored_abc), 0, 0, 0) == _zlib_data_error);
	// Fixed length three and distance one before any literal.
	wire[header_bytes] = final_fixed;
	wire[header_bytes + 1] = 2;
	wire[header_bytes + 2] = 0;
	CHECK("distance before start",
		zlib_unpack_buffer(decoded, &room, wire, sizeof(stored_abc), 0, 0, 0) == _zlib_data_error);

	// What the writer refuses.
	long calls = 0;
	length = sizeof(wire);
	CHECK("encoder allocation failure",
		zlib_pack_buffer(wire, &length, abc, 3, 3, refuse, count_release, &calls) == _zlib_memory_error && calls == 1);
	CHECK("unpaired callback",
		zlib_pack_buffer(wire, &length, abc, 3, 3, refuse, 0, &calls) == _zlib_stream_error && calls == 1);
	CHECK("bad level", zlib_pack_buffer(wire, &length, abc, 3, 10, 0, 0, 0) == _zlib_stream_error);
	CHECK("missing source", zlib_pack_buffer(wire, &length, 0, 3, 3, 0, 0, 0) == _zlib_stream_error);
	CHECK("negative size", zlib_pack_buffer(wire, &length, abc, -1, 3, 0, 0, 0) == _zlib_stream_error);
}

// A stream that is stopped and begun again, then fed and emptied a byte at a time.
// The limit of 80 steps is more than the stream needs. It ends the loop if the stream never finishes.
static void fragments()
{
	s_inflate_stream stream = {};
	CHECK("stream setup", zlib_inflate_stream_initialize(&stream, k_zlib_max_window_bits, "1", sizeof(stream)) == 0);
	if (!stream.state)
		return;
	stream.input = dynamic_stream;
	stream.output = decoded;
	stream.input_left = 4;
	CHECK("pause in a header", zlib_inflate_stream_run(&stream, 0) == 0 && !stream.input_left);
	CHECK("reset paused stream", zlib_inflate_stream_reset(&stream) == 0 &&
		!stream.total_input && !stream.total_output && stream.checksum == 1);

	stream.input = dynamic_stream;
	long result = 0;
	for (unsigned step = 0; step < 80 && result <= 0; ++step) {
		if (!stream.input_left && stream.total_input < sizeof(dynamic_stream))
			stream.input_left = 1;
		if (!stream.output_left && stream.total_output < 4)
			stream.output_left = 1;
		result = zlib_inflate_stream_run(&stream, 0);
		if (result < 0 && result != _zlib_buffer_error)
			break;
	}
	CHECK("bytewise streaming finishes",
		result == _zlib_stream_end && stream.total_input == sizeof(dynamic_stream) && stream.total_output == 4);
	CHECK("bytewise streaming result", !memcmp(decoded, "AAAA", 4) && stream.output == decoded + 4);
	CHECK("decoder teardown", zlib_inflate_stream_free(&stream) == 0 && !stream.state);
}

static void large_blocks()
{
	// Noise does not pack: it goes into stored blocks.
	unsigned generator = 1;
	for (unsigned i = 0; i < sizeof(source); ++i) {
		generator = generator * 1664525u + 1013904223u;
		source[i] = (byte)(generator >> 24);
	}
	long used = sizeof(wire);
	long length = sizeof(source);
	CHECK("stored fallback",
		zlib_pack_buffer(wire, &used, source, sizeof(source), 3, 0, 0, 0) == 0 &&
		(wire[header_bytes] & block_header_mask) == nonfinal_stored);
	const long block_count = (sizeof(source) + stored_limit - 1) / stored_limit;
	const long stored_bytes = sizeof(source) + container_bytes + block_count * stored_header;
	CHECK("second stored block", used == stored_bytes && wire[header_bytes + stored_header + stored_limit] == final_stored);
	CHECK("multiple stored blocks decode", zlib_unpack_buffer(decoded, &length, wire, used, 0, 0, 0) == 0 &&
		length == sizeof(source) && !memcmp(decoded, source, length));

	// A nonfinal stored block fills the window. A final fixed block copies
	// 258 bytes from distance 32768, then ends before two spare input bytes.
	const byte suffix[] = {0x1b, 0xbd, 0xff, 0x1f, 0, 0xa5, 0x5a};
	const byte begin[] = {nonfinal_stored, 0, 0x80, 0xff, 0x7f};
	enum { window_size = 1 << k_zlib_max_window_bits, short_window_bits = k_zlib_max_window_bits - 1 };
	enum { match_length = 258, copied = 5 };
	const unsigned suffix_offset = sizeof(begin) + window_size;
	memcpy(wire, begin, sizeof(begin));
	memcpy(wire + sizeof(begin), source, window_size);
	memcpy(wire + suffix_offset, suffix, sizeof(suffix));
	for (long bits = short_window_bits; bits <= k_zlib_max_window_bits; ++bits) {
		s_inflate_stream stream = {};
		CHECK("raw setup", zlib_inflate_stream_initialize(&stream, -bits, "1", sizeof(stream)) == 0);
		if (!stream.state)
			return;
		stream.input = wire;
		stream.input_left = suffix_offset + sizeof(suffix);
		stream.output = decoded;
		stream.output_left = window_size + copied;
		long status = zlib_inflate_stream_run(&stream, 0);
		if (bits == short_window_bits) {
			CHECK("distance exceeds configured window", status == _zlib_data_error);
		} else {
			CHECK("pause inside a wrapped match", status == 0 && stream.total_output == window_size + copied);
			stream.output_left = match_length - copied;
			CHECK("raw finish keeps following bytes",
				zlib_inflate_stream_run(&stream, _zlib_finish) == _zlib_stream_end &&
				stream.input_left == 2 && stream.input == wire + suffix_offset + sizeof(suffix) - 2 &&
				stream.input[0] == 0xa5 && stream.input[1] == 0x5a);
			CHECK("full distance survives wrapping",
				!memcmp(source, decoded, window_size) && !memcmp(source, decoded + window_size, match_length));
		}
		CHECK("raw teardown", zlib_inflate_stream_free(&stream) == 0);
	}
}

static void search_depth()
{
	// The final phrase follows forty short candidates with the same opening
	// bytes. The deeper search can still reach the original whole phrase.
	byte input[512];
	for (unsigned i = 0; i < 160; ++i)
		input[i] = (byte)(37 * i + 11);
	unsigned cursor = 160;
	for (unsigned i = 0; i < 40; ++i) {
		memcpy(input + cursor, input, 3);
		input[cursor + 3] = (byte)i;
		cursor += 4;
	}
	memcpy(input + cursor, input, 160);
	cursor += 160;
	long sizes[2] = {};
	for (int i = 0; i < 2; ++i) {
		sizes[i] = sizeof(wire);
		long decoded_size = cursor;
		CHECK("search depth encodes",
			zlib_pack_buffer(wire, &sizes[i], input, cursor, i ? 9 : 3, 0, 0, 0) == 0);
		memset(decoded, 0xa5, cursor);
		CHECK("search depth decodes",
			zlib_unpack_buffer(decoded, &decoded_size, wire, sizes[i], 0, 0, 0) == 0 &&
			decoded_size == (long)cursor && !memcmp(decoded, input, cursor));
	}
	CHECK("deeper search finds the older match", sizes[1] < sizes[0]);
}

int main()
{
	sums();
	round_trip(3);
	round_trip(9);
	examples();
	fragments();
	large_blocks();
	search_depth();
	return finish();
}

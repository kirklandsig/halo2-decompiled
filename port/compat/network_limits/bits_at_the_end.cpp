// Tests that the game takes no single bit from past the end of a message. A single bit read past the end is zero.
// The reader advances, so the connection sees the overflow and refuses the packet.
// The console takes the first single bit past the end from the next byte (STREAM_HOLDS_BIT in
// include/base/bitstream.h). Here the data ends where the memory does, so such a read stops the program.
// @with src/base/bitstream_reading_and_writing.cpp

#include "../../../src/network/network_streams.cpp"
#include "limits.h"

enum { BYTES = 8 };

/* Returns a stream of ones in the given mode. The next bit to read is at position. */
static s_bitstream *message_read_to(long position, long mode)
{
	static s_bitstream stream;
	unsigned char *data = memory_before_a_wall(BYTES);

	memset(data, 0xff, BYTES);
	stream_set_buffer(&stream, data, BYTES);
	stream.mode = mode;
	stream.bit_position = position;
	return &stream;
}

/* Returns true if the packet reader starts at bit position and stops at bit read_to.
   In skip mode it advances past each message fragment without saving it.
   The reader is cleared memory on which no constructor has run. The call names the class because
   a virtual call would need the table that the constructor sets. */
static bool packet_ends(long position, long read_to)
{
	static long reader[sizeof(c_network_message_stream) / sizeof(long)];
	s_bitstream *stream = message_read_to(position, _bitstream_mode_skipping);
	long identifier = 0;

	((c_network_message_stream *)reader)->c_network_message_stream::read_packet(&identifier, stream);
	return stream->bit_position == read_to;
}

static void port_test(void)
{
	enum { END = BYTES * k_stream_bits_per_byte, FRAGMENT_PREFIX_BITS = 2, FINAL_FRAGMENT_FLAG_BITS = 1 };

	limit_check(bitstream_read_flag(message_read_to(END - 1, _bitstream_mode_reading)), "the last bit of a message is read");
	limit_check(stream_read_bit(message_read_to(END - 1, _bitstream_mode_reading)), "by the short form too");
	limit_check(!bitstream_read_flag(message_read_to(END, _bitstream_mode_reading)), "the first bit past the end reads as zero");
	limit_check(!stream_read_bit(message_read_to(END, _bitstream_mode_reading)), "by the short form too");
	limit_check(packet_ends(END, END + k_fragment_end_bits), "a packet without the end of its list ends the list");
	/* The last two ones start a fragment. The missing final flag reads as zero, so the reader skips a full block. */
	limit_check(packet_ends(END - FRAGMENT_PREFIX_BITS, END + FINAL_FRAGMENT_FLAG_BITS + k_stream_fragment_bits + k_fragment_end_bits),
		"and one that ends before a piece of a message");
}

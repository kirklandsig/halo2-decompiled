/* Network messages pack numbers, flags and strings into a buffer, low bit first. stream_set_buffer
   attaches the buffer. bitstream_write_number and bitstream_read_number, which pack and unpack a number,
   are in bitstream_reading_and_writing.h. stream_overflowed reports a failed read or write. A saved
   position lets a sender back out a message that did not fit. event_dequantize_real turns an integer
   code back into a number in the range the sender used. */

#ifndef BITSTREAM_H
#define BITSTREAM_H

#include "base_definitions.h"
#include "bitstream_reading_and_writing.h"
#include "http_connection.h"
#include "layout_checks.h"

#define k_stream_bits_per_byte 8
#define k_bits_per_byte_shift 3
#define k_stream_word_bits 16
#define k_stream_dword_bits 32
#define k_stream_checkpoint_count 4
#define k_stream_warning_buffer_bytes 256

/* What a stream is used for at the moment. */
enum e_bitstream_mode
{
	_bitstream_mode_none,
	_bitstream_mode_writing,
	_bitstream_mode_written,
	_bitstream_mode_reading,
	/* Nothing selects this mode. Acknowledgements would be read without updating delivery
	   times, and entity updates would start from creation data instead of the latest state. */
	_bitstream_mode_skipping,
	_bitstream_mode_read
};

/* Reads and writes bits in a buffer. The position advances by the full request even past
   the end, so it shows overflow. The error flag records other failures. */
struct s_bitstream
{
	union
	{
		byte *data;
		dword *buffer;
	};
	long size_in_bytes;        /* Buffer capacity while writing, then the aligned message size. */
	long byte_alignment;       /* the size of what is written is rounded up to a multiple of this */
	long mode;                 /* an e_bitstream_mode */
	long bit_position;
	bool error;
	byte padding_after_error[3];
	long checkpoint_count;
	long checkpoints[k_stream_checkpoint_count];       /* the bit positions that stream_save_position saved */
	long discarded_bit_count;  /* Counts bits undone by the last write rollback plus those reported by channels appended since. */
	long rollback_count;       /* Counts rollbacks that undo writes, including those in appended channels. */

	/* Pops the last saved position. If discard is true, rewinds to it and clears the rest of the
	   buffer when undoing writes. Rewinding leaves the error flag alone. */
	void bitstream_pop_saved_position(bool discard);
};
CHECK_OFFSET(s_bitstream, error, 0x14);
CHECK_OFFSET(s_bitstream, checkpoint_count, 0x18);
CHECK_SIZE(s_bitstream, 0x34);

/* Reads one bit and returns true if it is set. See stream_read_bit below for what happens at the
   end of the data. Check for overflow afterward. */
bool bitstream_read_flag(s_bitstream *stream);

/* Writes bits from source, as many as fit. This and bitstream_read_buffer advance by the full request, even on
   overflow. Unaligned copies access whole dwords (32 bits each) and can read an extra source dword. */
void bitstream_write_buffer(s_bitstream *stream, void const *source, long bits);

/* Reads bits into destination, as far as there is data. Clears unused high bits of the last byte copied and
   leaves later bytes alone. Check for overflow before using the result. */
void bitstream_read_buffer(s_bitstream *stream, void *destination, long bits);

/* Returns true if the reader takes a bit from the buffer at this position. end is the number of
   bits in the data. The console also accepts the first bit past the end and reads it from the
   next byte. The PC version rejects it. */
#if GAME_BUILD
#define STREAM_HOLDS_BIT(position, end) ((position) < (end))
#else
#define STREAM_HOLDS_BIT(position, end) ((position) <= (end))
#endif

/* Reads one bit, advances by one and returns true if the bit is set, like bitstream_read_flag.
   The console reads the first bit past the end from the next byte. All later bits are false.
   On the PC every bit past the end is false. Check for overflow afterward. */
inline bool stream_read_bit(s_bitstream *stream)
{
	long position = stream->bit_position;
	bool bit = false;
	if (STREAM_HOLDS_BIT(position, stream->size_in_bytes << k_bits_per_byte_shift))
		bit = (stream->data[position / k_stream_bits_per_byte] &
			(1 << (position % k_stream_bits_per_byte))) != 0;
	stream->bit_position = position + 1;
	return bit;
}

/* Writes one bit if it fits and always advances, like bitstream_write_flag (bitstream_vectors.h).
   It only sets bits, so the buffer must start out as zeros. */
inline void stream_write_bit(s_bitstream *stream, bool value)
{
	if ((stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position >= 1 && value)
		stream->data[stream->bit_position / k_stream_bits_per_byte] |=
			(byte)(1 << (stream->bit_position % k_stream_bits_per_byte));
	stream->bit_position++;
}

/* Points a stream at a buffer of size bytes and resets the mode, position, checkpoints and error.
   The caller sets byte_alignment and, for writing, clears the buffer and the rollback counters. */
inline void stream_set_buffer(s_bitstream *stream, void const *data, long size)
{
	/* Readers and writers share this pointer. Only writers require writable storage. */
	stream->data = (byte *)data;
	stream->size_in_bytes = size;
	stream->mode = _bitstream_mode_none;
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
}

/* Pushes the current bit position on the stack of saved ones. The caller must keep at most four there.
   bitstream_pop_saved_position can rewind to the last one and clear any bits written since then. */
inline void stream_save_position(s_bitstream *stream)
{
	stream->checkpoints[stream->checkpoint_count++] = stream->bit_position;
}

/* Writes the low bits that fit and advances by the requested width, like bitstream_write_number_checked.
   If the value exceeds that width, formats and discards a warning. */
inline void stream_write_checked(s_bitstream *stream, dword value, long bits)
{
	if (bits < k_stream_dword_bits && value >= (dword)(1 << bits))
	{
		char message[k_stream_warning_buffer_bytes];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", value, 1 << bits);
	}
	bitstream_write_number(stream, value, bits);
}

/* Returns true if the current position is past the end or the error flag is set,
   like bitstream_has_failed. Forced inline to match the original's code. */
__forceinline bool stream_overflowed(s_bitstream *stream)
{
	bool result = stream->bit_position > (stream->size_in_bytes << k_bits_per_byte_shift);
	if (stream->error)
		result = true;
	return result;
}

/* Reads a string of 16-bit characters into buffer, up to count words including the terminator.
   Like bitstream_read_wide_string, it replaces the last word with zero and sets the stream's
   error flag if it reads count nonzero words. A read past the end can supply a zero, so check
   for overflow afterward. Supply count words and use count > 0. */
inline void read_word_string(s_bitstream *stream, word *buffer, long count)
{
	long i;
	for (i = 0; i < count; i++)
	{
		buffer[i] = (word)bitstream_read_number(stream, k_stream_word_bits);
		if (buffer[i] == 0)
			break;
	}
	if (i >= count)
	{
		buffer[count - 1] = 0;
		stream->error = true;
	}
}

/* Reads a string into buffer, up to count bytes including the terminator. If it reads count
   nonzero bytes, it replaces the last byte with zero and sets the stream's error flag.
   A read past the end can supply a zero, so check for overflow afterward. Use count > 0. */
inline void read_byte_string(s_bitstream *stream, byte *buffer, long count)
{
	long i;
	for (i = 0; i < count; i++)
	{
		buffer[i] = (byte)bitstream_read_number(stream, k_stream_bits_per_byte);
		if (buffer[i] == 0)
			break;
	}
	if (i >= count)
	{
		buffer[count - 1] = 0;
		stream->error = true;
	}
}

/* Maps codes 0 through maximum evenly onto minimum_value through maximum_value.
   Higher codes give maximum_value. */
static inline real event_dequantize_real(long value, long maximum, real minimum_value, real maximum_value)
{
	if (value == 0)
		return minimum_value;
	if (value >= maximum)
		return maximum_value;
	return (minimum_value * (maximum - value) + maximum_value * value) / maximum;
}

#endif

/* The stream of bits that network messages, entities and events are packed into: numbers, flags and strings
   take only as many bits as they need. The functions are in src/bitstream_reading_and_writing.cpp and
   src/bitstream_vectors.cpp; the small ones have inline copies here, for the codecs that expand them in
   place. */

#ifndef BITSTREAM_H
#define BITSTREAM_H

#include "base_definitions.h"
#include "bitstream_reading_and_writing.h"
#include "http_connection.h"

#define k_stream_bits_per_byte 8
#define k_bits_per_byte_shift 3
#define k_stream_dword_bits 32
#define k_stream_message_capacity 256

/* What a stream is used for at the moment. */
enum e_bitstream_mode
{
	_bitstream_mode_none,
	_bitstream_mode_writing,
	_bitstream_mode_written,
	_bitstream_mode_reading,
	_bitstream_mode_skipping,       /* reads past the fields without acting on them; nothing sets it */
	_bitstream_mode_read
};

/* A stream over a buffer. The position moves on even where there is no more room or data, so that a stream
   that went past its end can be told from its position alone. */
struct s_bitstream
{
	union
	{
		byte *data;
		dword *buffer;
	};
	long size_in_bytes;
	long byte_alignment;       /* the size of what is written is rounded up to a multiple of this */
	long mode;                 /* an e_bitstream_mode */
	long bit_position;
	bool error;
	byte unknown15[3];
	long checkpoint_count;
	long checkpoints[4];       /* the bit positions that stream_save_position saved */
	long discarded_bit_count;  /* bits undone by the last write rollback */
	long rollback_count;       /* the number of discards that took back written bits */

	/* drops the last saved position; with discard, the stream goes back to it */
	void bitstream_pop_saved_position(bool discard);
};

bool bitstream_read_flag(s_bitstream *stream);
void bitstream_write_buffer(s_bitstream *stream, void const *source, long bits);
void bitstream_read_buffer(s_bitstream *stream, void *destination, long bits);

/* Reads one bit (bitstream_read_flag). The test also lets the first bit after the end of the data through. */
inline bool stream_read_bit(s_bitstream *stream)
{
	long position = stream->bit_position;
	bool bit = false;
	if (position <= (stream->size_in_bytes << 3))
		bit = (stream->data[position / 8] & (1 << (position % 8))) != 0;
	stream->bit_position = position + 1;
	return bit;
}

/* Writes one bit (bitstream_write_flag). It only sets bits, so the buffer must start out as zeros. */
inline void stream_write_bit(s_bitstream *stream, bool value)
{
	if ((stream->size_in_bytes << 3) - stream->bit_position >= 1 && value)
		stream->data[stream->bit_position / 8] |= (byte)(1 << (stream->bit_position % 8));
	stream->bit_position++;
}

/* Points a stream at the start of a buffer. It leaves byte_alignment alone, which the caller sets. */
inline void stream_set_buffer(s_bitstream *stream, void const *data, long size)
{
	stream->data = (byte *)data;
	stream->size_in_bytes = size;
	stream->mode = _bitstream_mode_none;
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
}

/* The caller must keep at most four positions on the stack. bitstream_pop_saved_position can rewind
   to the last one and clear any bits written since then. */
inline void stream_save_position(s_bitstream *stream)
{
	stream->checkpoints[stream->checkpoint_count++] = stream->bit_position;
}

/* Writes a value that should fit in the given number of bits (bitstream_write_number_checked). The message
   about one that does not fit is made but goes nowhere. */
inline void stream_write_checked(s_bitstream *stream, dword value, long bits)
{
	if (bits < 32 && value >= (dword)(1 << bits))
	{
		char message[256];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", value, 1 << bits);
	}
	bitstream_write_number(stream, value, bits);
}

/* Tells whether the stream ran past the end of its data or failed (bitstream_has_failed). Forced inline to
   match the original's code. */
__forceinline bool stream_overflowed(s_bitstream *stream)
{
	bool result = stream->bit_position > (stream->size_in_bytes << 3);
	if (stream->error)
		result = true;
	return result;
}

/* Reads a string of 16 bit characters up to its zero, at most count of them with the zero
   (bitstream_read_wide_string). A string that does not end in time is cut off and fails the stream. */
inline void read_word_string(s_bitstream *stream, word *buffer, long count)
{
	long i;
	for (i = 0; i < count; i++)
	{
		buffer[i] = (word)bitstream_read_number(stream, 16);
		if (buffer[i] == 0)
			break;
	}
	if (i >= count)
	{
		buffer[count - 1] = 0;
		stream->error = true;
	}
}

/* The same for a string of 8 bit characters. */
inline void read_byte_string(s_bitstream *stream, byte *buffer, long count)
{
	long i;
	for (i = 0; i < count; i++)
	{
		buffer[i] = (byte)bitstream_read_number(stream, 8);
		if (buffer[i] == 0)
			break;
	}
	if (i >= count)
	{
		buffer[count - 1] = 0;
		stream->error = true;
	}
}

/* Returns the real that a quantized value stands for. The values 0 to maximum are spread evenly from
   minimum_value to maximum_value. */
static inline real event_dequantize_real(long value, long maximum, real minimum_value, real maximum_value)
{
	if (value == 0)
		return minimum_value;
	if (value >= maximum)
		return maximum_value;
	return (minimum_value * (maximum - value) + maximum_value * value) / maximum;
}

#endif

// @flags /O2 /Ob1 /Gr /arch:SSE
/* Packs network messages into a bit stream and reads them back. Start at bitstream_write_number and
   bitstream_read_number, near the end, which write and read a number in a given count of bits. Saved
   positions let the caller undo writes. bitstream_vectors.cpp uses the direction and logarithmic scale
   routines here to pack orientations and lengths. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitstream.h"
#include "bitstream_vectors.h"
#include "x87_round.h"
#include <math.h>
#include <string.h>
#include "bitstream_reading_and_writing.h"
#include "vector_magnitudes.h"

#define k_stream_byte_offset_mask 7
#define k_stream_dword_offset_mask 0x1f
#define k_bits_per_dword_shift 5
#define k_stream_byte_mask 0xff
#define k_stream_dword_mask 0xffffffff

#define k_roll_angle_steps 254
#define k_roll_angle_steps_real 254.f
#define k_roll_angle_step_radians 0.02473695f

// Tells whether the stream went past the end of its data or met an error.
// @retail 0x1946f0
bool bitstream_has_failed(s_bitstream *stream)
{
	bool result = stream->bit_position > (stream->size_in_bytes << k_bits_per_byte_shift);
	if (stream->error)
		result = true;
	return result;
}

/* Drops the last saved position. With discard the stream goes back to it, and a stream that is being written
   also gets the bits after it cleared. The division saved / 8 is repeated to match the original's code. */
// @retail 0x194710
void s_bitstream::bitstream_pop_saved_position(bool discard)
{
	long saved = checkpoints[--checkpoint_count];
	if (discard)
	{
		if (mode == _bitstream_mode_writing && saved < bit_position)
		{
			rollback_count++;
			discarded_bit_count = bit_position - saved;
			if (saved / k_stream_bits_per_byte < size_in_bytes)
				data[saved / k_stream_bits_per_byte] &= (byte)((1 << (saved % k_stream_bits_per_byte)) - 1);
			long bytes_to_clear = size_in_bytes - saved / k_stream_bits_per_byte - 1;
			if (bytes_to_clear >= 0)
			{
				if (bytes_to_clear > 0)
					memset(data + saved / k_stream_bits_per_byte + 1, 0, bytes_to_clear);
			}
		}
		bit_position = saved;
	}
}

// Sets the stream to read from its start, and fails it if the data starts with k_debug_marker.
// @retail 0x1947a0
void bitstream_begin_reading(s_bitstream *stream)
{
	stream->mode = _bitstream_mode_reading;
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	if (bitstream_read_number(stream, k_stream_dword_bits) == k_debug_marker)
	{
		stream->error = true;
		return;
	}
	stream->bit_position = 0;
	stream->error = false;
}

// Writes a number in the given number of bits. An oversized value loses its high bits.
// The game formats the warning and discards it.
// @retail 0x1947e0
void bitstream_write_number_checked(s_bitstream *stream, dword value, long bits)
{
	if (bits < k_stream_dword_bits && value >= (dword)(1 << bits))
	{
		char message[k_stream_message_capacity];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", value, 1 << bits);
	}
	bitstream_write_number(stream, value, bits);
}

// Writes the cross product of v and axis, in that order, to out.
// The two roll axes use this order of factors in each cross product to match the original's code.
PRIVATE __forceinline void vector_basis_cross(vector3f const *v, vector3f const *axis, vector3f *out)
{
	real k = axis->j * v->i - v->j * axis->i;
	real j = v->k * axis->i - v->i * axis->k;
	real i = v->j * axis->k - axis->j * v->k;
	out->i = i;
	out->j = j;
	out->k = k;
}

// Builds two unit vectors that are perpendicular to a direction and to each other. The world's forward or
// left axis, whichever is less parallel to the direction, decides how they are turned. The return value
// is the length of the second cross product before normalization.
// @retail 0x194870
real vector3f_build_perpendicular_axes(vector3f const *direction, vector3f *first_axis, vector3f *second_axis)
{
	if ((real)fabs(g_real_math_forward3d->i * direction->i + g_real_math_forward3d->j * direction->j +
		g_real_math_forward3d->k * direction->k) <
		(real)fabs(g_real_math_left3d->i * direction->i + g_real_math_left3d->j * direction->j +
		g_real_math_left3d->k * direction->k))
		vector_basis_cross(direction, g_real_math_forward3d, first_axis);
	else
		vector_basis_cross(g_real_math_left3d, direction, first_axis);
	vector3f_normalize_get_length(first_axis);
	vector_basis_cross(direction, first_axis, second_axis);
	return vector3f_normalize_get_length(second_axis);
}

// Computes the angle of forward around up, from -pi to pi. It is measured from the first
// axis that vector3f_build_perpendicular_axes gives for the up direction.
// @retail 0x1949b0
real direction_get_roll_angle(vector3f const *up_axis, vector3f const *forward_direction)
{
	vector3f first_axis, second_axis;
	vector3f_build_perpendicular_axes(up_axis, &first_axis, &second_axis);
	return (real)atan2(second_axis.i * forward_direction->i + second_axis.k * forward_direction->k + second_axis.j * forward_direction->j,
		first_axis.i * forward_direction->i + first_axis.j * forward_direction->j + first_axis.k * forward_direction->k);
}

// Rotates the first perpendicular axis by angle radians around a unit axis to undo direction_get_roll_angle.
// Returns the length of the result before normalization.
// @retail 0x194a10
real direction_roll_to_forward_vector(vector3f const *axis, real angle, vector3f *out)
{
	vector3f first_axis, second_axis;
	vector3f_build_perpendicular_axes(axis, &first_axis, &second_axis);
	real sine = (real)sin(angle);
	*out = first_axis;
	real cosine = (real)cos(angle);
	real axial_scale = (axis->i * out->i + axis->k * out->k + axis->j * out->j) * (1.f - cosine);
	real cross_j = out->k * axis->i - axis->k * out->i;
	real cross_k = axis->j * out->i - out->j * axis->i;
	real cross_i = axis->k * out->j - out->k * axis->j;
	out->i = axis->i * axial_scale + out->i * cosine - cross_i * sine;
	out->j = out->j * cosine + axis->j * axial_scale - cross_j * sine;
	out->k = out->k * cosine + axis->k * axial_scale - cross_k * sine;
	return vector3f_normalize_get_length(out);
}

// Writes a real between two bounds in the given number of bits, on a logarithmic scale, so that small values
// are kept more exactly than large ones. The bounds must be above 0.
// @retail 0x194b60
void bitstream_write_logarithmic_real(s_bitstream *stream, real value, real lo, real hi, long bits)
{
	long steps = (1 << bits) - 1;
	real log_lo = (real)log(lo);
	real log_offset = (real)log(value) - log_lo;
	real log_range = (real)log(hi) - log_lo;
	bitstream_write_number(stream, real_to_long(log_offset / (log_range / (real)steps)), bits);
}

// Writes a unit vector as the 17 bit index that direction_pack_unit_vector gives it.
// @retail 0x194bc0
void bitstream_write_direction(s_bitstream *stream, vector3f const *direction)
{
	long index = direction_pack_unit_vector(direction);
	if ((dword)index >= k_direction_limit)
	{
		char message[k_stream_message_capacity];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", index, k_direction_limit);
	}
	bitstream_write_number(stream, index, k_direction_bits);
}

// Reads a string of 16 bit characters up to its zero, at most count of them with the zero. A string that does
// not end in time is cut off and fails the stream. count must be positive.
// @retail 0x194fa0
void bitstream_read_wide_string(s_bitstream *stream, word *buffer, long count)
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

// Reads a real that bitstream_write_logarithmic_real wrote with the same bounds and number of bits.
// @retail 0x194ff0
real bitstream_read_logarithmic_real(s_bitstream *stream, real lo, real hi, long bits)
{
	long value = (long)bitstream_read_number(stream, bits);
	if (value != 0)
	{
		if (value >= (1 << bits) - 1)
			return hi;
		lo = (real)exp(event_dequantize_real(value, (1 << bits) - 1, (real)log(lo), (real)log(hi)));
	}
	return lo;
}

// Reads the up axis and reconstructs forward from the roll around it in steps of 1/254 of a turn.
// @retail 0x195240
void bitstream_read_forward_and_up(s_bitstream *stream, vector3f *forward, vector3f *up)
{
	if (bitstream_read_flag(stream))
		*up = *g_real_math_up3d;
	else
		direction_unpack_unit_vector(bitstream_read_number(stream, k_direction_bits), up);
	long value = (long)bitstream_read_number(stream, k_roll_angle_bits);
	real angle;
	if (value == 0)
		angle = -k_pi;
	else if (value < k_roll_angle_steps)
		angle = ((real)value * k_pi - (real)(k_roll_angle_steps - value) * k_pi) * (1.f / k_roll_angle_steps_real);
	else
		angle = k_pi;
	direction_roll_to_forward_vector(up, angle, forward);
}

// Tells whether two reals are less than one step apart on the logarithmic scale from lo to hi that the given
// number of bits has. Negative values never match.
// @retail 0x1952f0
bool logarithmic_reals_match(real value_a, real value_b, real lo, real hi, long bits)
{
	bool result = false;
	if (value_a >= 0.f && value_b >= 0.f)
	{
		long steps = (1 << bits) - 1;
		if (fabs(log(value_b) - log(value_a)) < (log(hi) - (real)log(lo)) / (real)steps)
			result = true;
	}
	return result;
}

// Tells whether two orientations are close enough for the simulation to take them as the same. The up axes
// must pass quantized_equal, which allows about 13 degrees. The forward angles around the first up axis must
// differ by less than one roll step, 1/254 of a turn, allowing for wraparound.
// @retail 0x195560
bool forward_and_up_match(vector3f const *forward_a, vector3f const *up_a,
	vector3f const *forward_b, vector3f const *up_b)
{
	bool result = false;
	if (up_a->quantized_equal(up_b))
	{
		real angle_a = direction_get_roll_angle(up_a, forward_a);
		real angle_b = direction_get_roll_angle(up_a, forward_b);
		real difference = (real)fabs(angle_b - angle_a);
		if (difference < k_roll_angle_step_radians)
			result = true;
		else
			result = fabs(difference - k_two_pi) < k_roll_angle_step_radians;
	}
	return result;
}

// Writes bits from a buffer, as far as there is room. The position moves on by the full number of them.
// Unaligned writes can read an extra source dword.
// @retail 0x1955d0
void bitstream_write_buffer(s_bitstream *stream, void const *source, long bits)
{
	long position = stream->bit_position;
	long remaining = stream->size_in_bytes * k_stream_bits_per_byte - position;
	long copy_bits;
	if (remaining > bits)
		copy_bits = bits;
	else
		copy_bits = remaining;
	if (copy_bits > 0)
	{
		if (position % k_stream_bits_per_byte == 0)
		{
			// Copy whole bytes and clear any extra bits in the last one.
			memcpy(stream->data + (position >> k_bits_per_byte_shift), source,
				(copy_bits + (k_stream_bits_per_byte - 1)) >> k_bits_per_byte_shift);
			if (((stream->bit_position + copy_bits) & k_stream_byte_offset_mask) != 0)
				stream->data[(stream->bit_position + copy_bits) >> k_bits_per_byte_shift] &=
					(byte)(k_stream_byte_mask >> (k_stream_bits_per_byte -
					((stream->bit_position + copy_bits) & k_stream_byte_offset_mask)));
		}
		else
		{
			long shift = position % k_stream_dword_bits;
			dword *end = stream->buffer + ((position + copy_bits - 1) >> k_bits_per_dword_shift) + 1;
			dword *destination = stream->buffer + (position >> k_bits_per_dword_shift);
			dword const *source_word = (dword const *)source;
			// Preserve the prefix, then join adjacent source words across each boundary.
			*destination++ |= *source_word << shift;
			if (destination < end)
			{
				do
				{
					*destination = *source_word >> (k_stream_dword_bits - shift);
					source_word++;
					*destination++ |= *source_word << shift;
				}
				while (destination < end);
			}

			// The loop can read an extra source word. Mask off everything past the requested bits.
			if (((stream->bit_position + copy_bits) & k_stream_dword_offset_mask) != 0)
			{
				dword *last = stream->buffer + ((stream->bit_position + copy_bits) >> k_bits_per_dword_shift);
				*last &= k_stream_dword_mask >> (k_stream_dword_bits -
					((stream->bit_position + copy_bits) & k_stream_dword_offset_mask));
			}
		}
	}
	stream->bit_position += bits;
}

// Writes a number in the given number of bits, as far as there is room. The position moves on by all of them.
// The first word is updated with bitwise OR, so unwritten bits must be zero. The mask is applied twice
// to match the original's code.
// @retail 0x195720
void bitstream_write_number(s_bitstream *stream, dword value, long count)
{
	long remaining = (stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position;
	long write_bits;
	if (remaining > count)
		write_bits = count;
	else
		write_bits = remaining;
	if (0 < write_bits)
	{
		value &= k_stream_dword_mask >> (k_stream_dword_bits - write_bits);
		long first;
		first = stream->bit_position >> k_bits_per_dword_shift;
		long last = (stream->bit_position + write_bits - 1) >> k_bits_per_dword_shift;
		long offset = stream->bit_position & k_stream_dword_offset_mask;
		value &= k_stream_dword_mask >> (k_stream_dword_bits - write_bits);
		if (first == last)
			stream->buffer[first] |= value << offset;
		else
		{
			stream->buffer[first] |= value << offset;
			stream->buffer[first + 1] = value >> (k_stream_dword_bits - offset);
		}
	}
	stream->bit_position += count;
}

// Reads one bit as true or false and moves on by one. Bits past the end of the data are false, except for the
// first one on the console: its test lets that one through and takes it from the next byte. With GAME_BUILD it
// is false like the others.
// @retail 0x1957d0
bool bitstream_read_flag(s_bitstream *stream)
{
	long position = stream->bit_position;
	bool bit = false;
#if GAME_BUILD /* The first bit after the end of the data is not read here and stays false. */
	if (position < (stream->size_in_bytes << k_bits_per_byte_shift))
#else
	if (position <= (stream->size_in_bytes << k_bits_per_byte_shift))
#endif
		bit = (stream->data[position / k_stream_bits_per_byte] & (1 << (position % k_stream_bits_per_byte))) != 0;
	stream->bit_position = position + 1;
	return bit;
}

// Reads the given number of bits into a buffer, as far as there is data. The unused bits of the last byte
// become 0, and the bytes after it are kept. The position advances by the full requested count.
// Unaligned reads access whole dwords and can read one extra.
// @retail 0x195820
void bitstream_read_buffer(s_bitstream *stream, void *destination, long bits)
{
	long remaining = stream->size_in_bytes * k_stream_bits_per_byte - stream->bit_position;
	long copy_bits = remaining > bits ? bits : remaining;
	if (copy_bits > 0)
	{
		long position = stream->bit_position;
		if (position % k_stream_bits_per_byte == 0)
		{
			byte const *source = stream->data + (position >> k_bits_per_byte_shift);
			memcpy(destination, source,
				(copy_bits + (k_stream_bits_per_byte - 1)) >> k_bits_per_byte_shift);
			long tail = copy_bits & k_stream_byte_offset_mask;
			if (tail != 0)
				((byte *)destination)[copy_bits >> k_bits_per_byte_shift] =
					((byte *)destination)[copy_bits >> k_bits_per_byte_shift] &
					(byte)(k_stream_byte_mask >> (k_stream_bits_per_byte - tail));
		}
		else
		{
			long shift = position % k_stream_dword_bits;
			dword const *source_word = stream->buffer + (position >> k_bits_per_dword_shift);
			dword *end = (dword *)destination + ((copy_bits - 1) >> k_bits_per_dword_shift) + 1;
			dword *destination_word = (dword *)destination;
			long tail = copy_bits & k_stream_dword_offset_mask;

			// The word stores below must leave later bytes of the destination intact.
			dword saved_bytes = 0;
			if (tail > 0)
			{
				dword bytes = (tail + (k_stream_bits_per_byte - 1)) >> k_bits_per_byte_shift;
				if (bytes < (long)sizeof(dword))
					saved_bytes = (k_stream_dword_mask << (bytes * k_stream_bits_per_byte)) &
						destination_word[copy_bits >> k_bits_per_dword_shift];
			}

			// Join the low and high parts of each unaligned word.
			while (destination_word < end)
			{
				*destination_word = *source_word >> shift;
				source_word++;
				*destination_word++ |= *source_word << (k_stream_dword_bits - shift);
			}
			if (tail != 0)
			{
				dword *last = (dword *)destination + (copy_bits >> k_bits_per_dword_shift);
				*last = (*last & (k_stream_dword_mask >> (k_stream_dword_bits - tail))) | saved_bytes;
			}
		}
	}
	stream->bit_position += bits;
}

// Reads a number of the given number of bits. Bits past the end of the data read as 0.
// @retail 0x1959c0
dword bitstream_read_number(s_bitstream *stream, long count)
{
	long position = stream->bit_position;
	long remaining = (stream->size_in_bytes << k_bits_per_byte_shift) - position;
	dword result = 0;
	long read_bits;
	if (remaining > count)
		read_bits = count;
	else
		read_bits = remaining;
	if (read_bits > 0)
	{
		long first = position >> k_bits_per_dword_shift;
		long last = (position + read_bits - 1) >> k_bits_per_dword_shift;
		long offset = position & k_stream_dword_offset_mask;
		if (first == last)
			result = stream->buffer[first] >> offset;
		else
			result = (stream->buffer[first + 1] << (k_stream_dword_bits - offset)) | (stream->buffer[first] >> offset);
		result &= k_stream_dword_mask >> (k_stream_dword_bits - read_bits);
	}
	stream->bit_position = position + count;
	return result;
}

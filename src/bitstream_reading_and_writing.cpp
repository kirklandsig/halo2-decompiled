// @flags /O2 /Ob1 /Gr /arch:SSE
/* Packs network messages into a bit stream and reads them back. Saved positions let the caller undo
   writes. The vector codecs in bitstream_vectors.cpp use the direction and logarithmic scale routines
   here to pack orientations and lengths. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitstream.h"
#include "bitstream_vectors.h"
#include "x87_round.h"
#include <math.h>
#include <string.h>
#include "bitstream_reading_and_writing.h"
#include "render_light_setup.h"

// Tells whether the stream went past the end of its data or met an error.
// @retail 0x1946f0
bool bitstream_has_failed(s_bitstream *stream)
{
	bool result = stream->bit_position > (stream->size_in_bytes << 3);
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
			if (saved / 8 < size_in_bytes)
				data[saved / 8] &= (byte)((1 << (saved % 8)) - 1);
			long count = size_in_bytes - saved / 8 - 1;
			if (count >= 0)
			{
				if (count > 0)
					memset(data + saved / 8 + 1, 0, count);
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
	if (bitstream_read_number(stream, 32) == k_debug_marker)
	{
		stream->error = true;
		return;
	}
	stream->bit_position = 0;
	stream->error = false;
}

// Writes a number in the given number of bits. One that does not fit loses its high bits; the message about
// it is made but goes nowhere.
// @retail 0x1947e0
void bitstream_write_number_checked(s_bitstream *stream, dword value, long bits)
{
	if (bits < 32 && value >= (dword)(1 << bits))
	{
		char message[256];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", value, 1 << bits);
	}
	bitstream_write_number(stream, value, bits);
}

/* Computes the cross product of v and axis. */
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
real vector3f_build_perpendicular_axes(vector3f const *v, vector3f *a, vector3f *b)
{
	if ((real)fabs(g_real_math_forward3d->i * v->i + g_real_math_forward3d->j * v->j + g_real_math_forward3d->k * v->k) < (real)fabs(g_real_math_left3d->i * v->i + g_real_math_left3d->j * v->j + g_real_math_left3d->k * v->k))
		vector_basis_cross(v, g_real_math_forward3d, a);
	else
		vector_basis_cross(g_real_math_left3d, v, a);
	vector3f_normalize_get_length(a);
	vector_basis_cross(v, a, b);
	return vector3f_normalize_get_length(b);
}

// Computes the angle of the vector w around the direction v, from -pi to pi. It is measured from the first
// axis that vector3f_build_perpendicular_axes gives for the direction.
// @retail 0x1949b0
real direction_get_roll_angle(vector3f const *v, vector3f const *w)
{
	vector3f a, b;
	vector3f_build_perpendicular_axes(v, &a, &b);
	return (real)atan2(b.i * w->i + b.k * w->k + b.j * w->j, a.i * w->i + a.j * w->j + a.k * w->k);
}

// Rotates the first perpendicular axis by angle radians around a unit axis to undo direction_get_roll_angle.
// Returns the length of the result before normalization.
// @retail 0x194a10
real direction_roll_to_up_vector(vector3f const *axis, real angle, vector3f *out)
{
	vector3f a, b;
	vector3f_build_perpendicular_axes(axis, &a, &b);
	real s = (real)sin(angle);
	*out = a;
	real c = (real)cos(angle);
	real k = (axis->i * out->i + axis->k * out->k + axis->j * out->j) * (1.f - c);
	real cross_j = out->k * axis->i - axis->k * out->i;
	real cross_k = axis->j * out->i - out->j * axis->i;
	real cross_i = axis->k * out->j - out->k * axis->j;
	out->i = axis->i * k + out->i * c - cross_i * s;
	out->j = out->j * c + axis->j * k - cross_j * s;
	out->k = out->k * c + axis->k * k - cross_k * s;
	return vector3f_normalize_get_length(out);
}

// Writes a real between two bounds in the given number of bits, on a logarithmic scale, so that small values
// are kept more exactly than large ones. The bounds must be above 0.
// @retail 0x194b60
void bitstream_write_logarithmic_real(s_bitstream *stream, real value, real lo, real hi, long bits)
{
	long n = (1 << bits) - 1;
	real log_lo = (real)log(lo);
	real a = (real)log(value) - log_lo;
	real b = (real)log(hi) - log_lo;
	bitstream_write_number(stream, real_to_long(a / (b / (real)n)), bits);
}

// Writes a unit vector as the 17 bit index that direction_pack_unit_vector gives it.
// @retail 0x194bc0
void bitstream_write_direction(s_bitstream *stream, vector3f const *direction)
{
	long index = direction_pack_unit_vector(direction);
	if ((dword)index >= k_direction_limit)
	{
		char message[256];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", index, k_direction_limit);
	}
	bitstream_write_number(stream, index, k_direction_bits);
}

// Reads a string of 16 bit characters up to its zero, at most count of them with the zero. A string that does
// not end in time is cut off and fails the stream.
// @retail 0x194fa0
void bitstream_read_wide_string(s_bitstream *stream, word *buffer, long count)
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

// Reads a forward and an up vector that bitstream_write_forward_and_up wrote: the direction, and the angle of
// the up vector around it in steps of 1/254 of a turn.
// @retail 0x195240
void bitstream_read_forward_and_up(s_bitstream *stream, vector3f *up, vector3f *forward)
{
	if (bitstream_read_flag(stream))
		*forward = *g_real_math_up3d;
	else
		direction_unpack_unit_vector(bitstream_read_number(stream, k_direction_bits), forward);
	long value = (long)bitstream_read_number(stream, 8);
	real angle;
	if (value == 0)
		angle = -k_pi;
	else if (value < 254)
		angle = ((real)value * k_pi - (real)(254 - value) * k_pi) * (1.f / 254.f);
	else
		angle = k_pi;
	direction_roll_to_up_vector(forward, angle, up);
}

// Tells whether two reals are less than one step apart on the logarithmic scale from lo to hi that the given
// number of bits has. Negative values never match.
// @retail 0x1952f0
bool logarithmic_reals_match(real value_a, real value_b, real lo, real hi, long bits)
{
	bool result = false;
	if (value_a >= 0.f && value_b >= 0.f)
	{
		long n = (1 << bits) - 1;
		if (fabs(log(value_b) - log(value_a)) < (log(hi) - (real)log(lo)) / (real)n)
			result = true;
	}
	return result;
}

// The forward directions must pass quantized_equal. Both up angles are measured around the first forward
// direction and must differ by less than 1/254 of a turn, allowing for wraparound.
// @retail 0x195560
bool forward_and_up_match(vector3f const *up_a, vector3f const *a, vector3f const *up_b, vector3f const *b)
{
	bool result = false;
	if (a->quantized_equal(b))
	{
		real angle_a = direction_get_roll_angle(a, up_a);
		real angle_b = direction_get_roll_angle(a, up_b);
		real difference = (real)fabs(angle_b - angle_a);
		if (difference < 0.024736950173974037f)
			result = true;
		else
			result = fabs(difference - k_two_pi) < 0.024736950173974037f;
	}
	return result;
}

// Writes bits from a buffer, as far as there is room. The position moves on by the full number of them.
// @retail 0x1955d0
void bitstream_write_buffer(s_bitstream *stream, void const *source, long bits)
{
	long position = stream->bit_position;
	long remaining = stream->size_in_bytes * 8 - position;
	long n;
	if (remaining > bits)
		n = bits;
	else
		n = remaining;
	if (n > 0)
	{
		if (position % 8 == 0)
		{
			memcpy(stream->data + (position >> 3), source, (n + 7) >> 3);
			if (((stream->bit_position + n) & 7) != 0)
				stream->data[(stream->bit_position + n) >> 3] &= (byte)(0xff >> (8 - ((stream->bit_position + n) & 7)));
		}
		else
		{
			long shift = position % 32;
			dword *end = stream->buffer + ((position + n - 1) >> 5) + 1;
			dword *destination = stream->buffer + (position >> 5);
			dword const *s = (dword const *)source;
			*destination++ |= *s << shift;
			if (destination < end)
			{
				do
				{
					*destination = *s >> (32 - shift);
					s++;
					*destination++ |= *s << shift;
				}
				while (destination < end);
			}
			if (((stream->bit_position + n) & 0x1f) != 0)
			{
				dword *last = stream->buffer + ((stream->bit_position + n) >> 5);
				*last &= 0xffffffff >> (32 - ((stream->bit_position + n) & 0x1f));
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
	long remaining = (stream->size_in_bytes << 3) - stream->bit_position;
	long n;
	if (remaining > count)
		n = count;
	else
		n = remaining;
	if (0 < n)
	{
		value &= 0xffffffff >> (32 - n);
		long first;
		first = stream->bit_position >> 5;
		long last = (stream->bit_position + n - 1) >> 5;
		long offset = stream->bit_position & 0x1f;
		value &= 0xffffffff >> (32 - n);
		if (first == last)
			stream->buffer[first] |= value << offset;
		else
		{
			stream->buffer[first] |= value << offset;
			stream->buffer[first + 1] = value >> (32 - offset);
		}
	}
	stream->bit_position += count;
}

// Reads one bit as true or false. The test also lets the first bit after the end of the data through.
// @retail 0x1957d0
bool bitstream_read_flag(s_bitstream *stream)
{
	long position = stream->bit_position;
	bool bit = false;
	if (position <= (stream->size_in_bytes << 3))
		bit = (stream->data[position / 8] & (1 << (position % 8))) != 0;
	stream->bit_position = position + 1;
	return bit;
}

// Reads the given number of bits into a buffer, as far as there is data. The unused bits of the last byte
// become 0, and the bytes after it are kept. The position advances by the full requested count.
// @retail 0x195820
void bitstream_read_buffer(s_bitstream *stream, void *destination, long bits)
{
	long remaining = stream->size_in_bytes * 8 - stream->bit_position;
	long n = remaining > bits ? bits : remaining;
	if (n > 0)
	{
		long position = stream->bit_position;
		if (position % 8 == 0)
		{
			byte const *source = stream->data + (position >> 3);
			memcpy(destination, source, (n + 7) >> 3);
			long tail = n & 7;
			if (tail != 0)
				((byte *)destination)[n >> 3] = ((byte *)destination)[n >> 3] & (byte)(0xff >> (8 - tail));
		}
		else
		{
			long shift = position % 32;
			dword const *s = stream->buffer + (position >> 5);
			dword *end = (dword *)destination + ((n - 1) >> 5) + 1;
			dword *d = (dword *)destination;
			long tail = n & 0x1f;
			dword saved = 0;
			if (tail > 0)
			{
				dword bytes = (tail + 7) >> 3;
				if (bytes < 4)
					saved = (0xffffffff << (bytes * 8)) & d[n >> 5];
			}
			while (d < end)
			{
				*d = *s >> shift;
				s++;
				*d++ |= *s << (32 - shift);
			}
			if (tail != 0)
			{
				dword *last = (dword *)destination + (n >> 5);
				*last = (*last & (0xffffffff >> (32 - tail))) | saved;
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
	long remaining = (stream->size_in_bytes << 3) - position;
	dword result = 0;
	long n;
	if (remaining > count)
		n = count;
	else
		n = remaining;
	if (n > 0)
	{
		long first = position >> 5;
		long last = (position + n - 1) >> 5;
		long offset = position & 0x1f;
		if (first == last)
			result = stream->buffer[first] >> offset;
		else
			result = (stream->buffer[first + 1] << (32 - offset)) | (stream->buffer[first] >> offset);
		result &= 0xffffffff >> (32 - n);
	}
	stream->bit_position = position + count;
	return result;
}

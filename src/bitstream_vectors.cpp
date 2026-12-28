// @flags /O2 /Gr /arch:SSE
/* Packs vectors as a direction and a length, and orientations as a direction and an angle.
   The table of icosahedron faces maps packed directions back to points in space.
   This file also writes single-bit flags and tests whether two vectors are close enough for the
   simulation to take them as the same. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitstream.h"
#include "bitstream_vectors.h"
#include "normalize3d.h"
#include <math.h>
#include "x87_round.h"
#include "bitstream_reading_and_writing.h"
#include "port_differences.h"

enum
{
	k_face_coordinate_bits = 6,
	k_face_coordinate_mask = (1 << k_face_coordinate_bits) - 1
};

#define k_direction_grid_max 63.f
#define k_direction_face_edge_length 2.f
#define k_roll_angle_steps_per_radian 40.425354f    /* 254 for a turn */

/* The 20 faces of an icosahedron, in the order of g_icosahedron_face_planes_table: a scale, the two axes in
   the face, its normal, and one of its corners. */
s_direction_face g_icosahedron_face_frames_table[k_direction_face_count] =
{
	{ 1.0f, { { { 0.0f, 0.0f, 1.0f } }, { { 0.934172f, -0.356822f, 0.0f } }, { { 0.356822f, 0.934172f, 0.0f } } }, { { 0.0f, 1.618034f, -1.0f } } },
	{ 1.0f, { { { 0.0f, 0.0f, -1.0f } }, { { -0.934172f, -0.356822f, 0.0f } }, { { -0.356822f, 0.934172f, 0.0f } } }, { { 0.0f, 1.618034f, 1.0f } } },
	{ 1.0f, { { { -0.5f, 0.809017f, -0.309017f } }, { { -0.866025f, -0.467086f, 0.178411f } }, { { 0.0f, 0.356822f, 0.934172f } } }, { { 1.0f, 0.0f, 1.618034f } } },
	{ 1.0f, { { { 0.5f, -0.809017f, 0.309017f } }, { { 0.645497f, 0.110264f, -0.755761f } }, { { 0.57735f, 0.57735f, 0.57735f } } }, { { 0.0f, 1.618034f, 1.0f } } },
	{ 1.0f, { { { 0.5f, 0.809017f, -0.309017f } }, { { -0.645497f, 0.110264f, -0.755761f } }, { { -0.57735f, 0.57735f, 0.57735f } } }, { { -1.0f, 0.0f, 1.618034f } } },
	{ 1.0f, { { { 0.5f, -0.809017f, -0.309017f } }, { { -0.866025f, -0.467086f, -0.178411f } }, { { 0.0f, 0.356822f, -0.934172f } } }, { { 0.0f, 1.618034f, -1.0f } } },
	{ 1.0f, { { { -0.5f, 0.809017f, 0.309017f } }, { { 0.645497f, 0.110264f, 0.755761f } }, { { 0.57735f, 0.57735f, -0.57735f } } }, { { 1.0f, 0.0f, -1.618034f } } },
	{ 1.0f, { { { -0.5f, -0.809017f, -0.309017f } }, { { -0.645497f, 0.110264f, 0.755761f } }, { { -0.57735f, 0.57735f, -0.57735f } } }, { { 0.0f, 1.618034f, -1.0f } } },
	{ 1.0f, { { { 0.0f, 0.0f, -1.0f } }, { { 0.934172f, 0.356822f, 0.0f } }, { { 0.356822f, -0.934172f, 0.0f } } }, { { 0.0f, -1.618034f, 1.0f } } },
	{ 1.0f, { { { 0.0f, 0.0f, 1.0f } }, { { -0.934172f, 0.356822f, 0.0f } }, { { -0.356822f, -0.934172f, 0.0f } } }, { { 0.0f, -1.618034f, -1.0f } } },
	{ 1.0f, { { { 0.5f, 0.809017f, 0.309017f } }, { { -0.866025f, 0.467086f, 0.178411f } }, { { 0.0f, -0.356822f, 0.934172f } } }, { { 0.0f, -1.618034f, 1.0f } } },
	{ 1.0f, { { { -0.5f, -0.809017f, -0.309017f } }, { { 0.645497f, -0.110264f, -0.755761f } }, { { 0.57735f, -0.57735f, 0.57735f } } }, { { 1.0f, 0.0f, 1.618034f } } },
	{ 1.0f, { { { -0.5f, 0.809017f, 0.309017f } }, { { -0.645497f, -0.110264f, -0.755761f } }, { { -0.57735f, -0.57735f, 0.57735f } } }, { { 0.0f, -1.618034f, 1.0f } } },
	{ 1.0f, { { { -0.5f, -0.809017f, 0.309017f } }, { { -0.866025f, 0.467086f, -0.178411f } }, { { 0.0f, -0.356822f, -0.934172f } } }, { { 1.0f, 0.0f, -1.618034f } } },
	{ 1.0f, { { { 0.5f, 0.809017f, -0.309017f } }, { { 0.645497f, -0.110264f, 0.755761f } }, { { 0.57735f, -0.57735f, -0.57735f } } }, { { 0.0f, -1.618034f, -1.0f } } },
	{ 1.0f, { { { 0.5f, -0.809017f, 0.309017f } }, { { -0.645497f, -0.110264f, 0.755761f } }, { { -0.57735f, -0.57735f, -0.57735f } } }, { { -1.0f, 0.0f, -1.618034f } } },
	{ 1.0f, { { { -0.309017f, -0.5f, 0.809017f } }, { { 0.178411f, -0.866025f, -0.467086f } }, { { 0.934172f, 0.0f, 0.356822f } } }, { { 1.618034f, 1.0f, 0.0f } } },
	{ 1.0f, { { { 0.309017f, 0.5f, 0.809017f } }, { { 0.178411f, -0.866025f, 0.467086f } }, { { 0.934172f, 0.0f, -0.356822f } } }, { { 1.0f, 0.0f, -1.618034f } } },
	{ 1.0f, { { { -0.309017f, 0.5f, -0.809017f } }, { { -0.178411f, -0.866025f, -0.467086f } }, { { -0.934172f, 0.0f, 0.356822f } } }, { { -1.0f, 0.0f, 1.618034f } } },
	{ 1.0f, { { { 0.309017f, -0.5f, -0.809017f } }, { { -0.178411f, -0.866025f, 0.467086f } }, { { -0.934172f, 0.0f, -0.356822f } } }, { { -1.618034f, 1.0f, 0.0f } } }
};

/* Brings a vector to unit length and returns its old length. One shorter than 0.0001 is kept and gives 0.
   Written this way to match the original's code. */
static __forceinline real normalize_decoded_direction(vector3f *direction)
{
	real length = (real)sqrt(direction->i * direction->i +
		(direction->j * direction->j + direction->k * direction->k));
	if (!(fabs(length) < k_real_epsilon))
	{
		real inverse_length = 1.f / length;
		direction->i = inverse_length * direction->i;
		direction->j = inverse_length * direction->j;
		direction->k = direction->k * inverse_length;
		return length;
	}
	return 0.f;
}

// Writes a flag as one bit. Sets the bit for true if there is room. False leaves it alone. Moves the position on in
// any case.
// @retail 0x194830
void bitstream_write_flag(s_bitstream *stream, bool value)
{
	if (stream->size_in_bytes * k_stream_bits_per_byte - stream->bit_position >= 1 && value)
		stream->data[stream->bit_position / k_stream_bits_per_byte] |=
			(byte)(1 << (stream->bit_position % k_stream_bits_per_byte));
	stream->bit_position++;
}

// Writes a vector as its direction and its length, on a logarithmic scale from lo to hi. A vector shorter
// than lo is written as a single set bit, and one longer than hi gets the length hi.
// @retail 0x194c10
void bitstream_write_direction_and_length(s_bitstream *stream, vector3f const *vector, real lo, real hi, long length_bits)
{
	vector3f direction = *vector;
	real magnitude = normalize3d(&direction);
	if (magnitude > hi)
		magnitude = hi;
	if (magnitude >= lo)
	{
		bitstream_write_flag(stream, false);
		bitstream_write_direction(stream, &direction);
		bitstream_write_logarithmic_real(stream, magnitude, lo, hi, length_bits);
	}
	else
		bitstream_write_flag(stream, true);
}

/* Turns a direction index into a point in the plane of an icosahedron face. The high bits select the face.
   The low bits give the two coordinates of one point on a 64 by 64 grid. Both coordinates run from 0 to 2,
   the length of an edge. The caller normalizes the result. */
static __forceinline void decode_direction(long index, vector3f *direction)
{
	direction->k = 0.f;
	direction->i = (real)(index & k_face_coordinate_mask) * (1.f / k_direction_grid_max);
	direction->j = (real)((index >> k_face_coordinate_bits) & k_face_coordinate_mask) * (1.f / k_direction_grid_max);
	direction->i = direction->i * k_direction_face_edge_length;
	direction->j = direction->j * k_direction_face_edge_length;
	real x = direction->i;
	real y = direction->j;
	real z = direction->k;
	s_direction_face const *face = &g_icosahedron_face_frames_table[index >> (2 * k_face_coordinate_bits)];
	if (face->scale != 1.f)
	{
		x = face->scale * x;
		y = face->scale * y;
		z = face->scale * z;
	}
	direction->i = z * face->axes[2].i + y * face->axes[1].i + x * face->axes[0].i + face->origin.i;
	direction->j = z * face->axes[2].j + y * face->axes[1].j + x * face->axes[0].j + face->origin.j;
	direction->k = z * face->axes[2].k + y * face->axes[1].k + x * face->axes[0].k + face->origin.k;
}

// Writes an orientation as the up axis and the angle of forward around it. A single set bit stands for
// world up when each component is within k_real_epsilon of it. Otherwise a clear bit precedes the direction
// index. The angle is measured around the up axis as the reader will unpack it.
// The game formats a warning for an index that does not fit in 17 bits and discards it.
// @retail 0x194d30
void bitstream_write_forward_and_up(s_bitstream *stream, vector3f const *forward, vector3f const *up)
{
	vector3f direction;
	if (!(fabs(up->i - g_real_math_up3d->i) < k_real_epsilon &&
		fabs(up->j - g_real_math_up3d->j) < k_real_epsilon &&
		fabs(up->k - g_real_math_up3d->k) < k_real_epsilon))
	{
		long index = direction_pack_unit_vector(up);
		bitstream_write_flag(stream, false);
		if ((dword)index >= k_direction_limit)
		{
			char message[k_stream_warning_buffer_bytes];
			message[0] = 0;
			csprintf_256(message, "%u exceeds max value of %u", index, k_direction_limit);
		}
		bitstream_write_number(stream, index, k_direction_bits);
		decode_direction(index, &direction);
		normalize_decoded_direction(&direction);
	}
	else
	{
		bitstream_write_flag(stream, true);
		direction = *g_real_math_up3d;
	}
	real angle = direction_get_roll_angle(&direction, forward);
	bitstream_write_number(stream, real_to_long((angle - -k_pi) * k_roll_angle_steps_per_radian), k_roll_angle_bits);
}

// Reads a vector that bitstream_write_direction_and_length wrote with the same bounds and number of bits. One
// that was too short comes back as zero.
// @retail 0x195070
void bitstream_read_direction_and_length(s_bitstream *stream, vector3f *out, real lo, real hi, long length_bits)
{
	if (!bitstream_read_flag(stream))
	{
		long index = (long)bitstream_read_number(stream, k_direction_bits);
		// The bits can name 32 faces, but the table has 20. The console requires a face from 0 to 19.
		// On the PC an index for any other face becomes the last valid index.
		PORT_SET_IF(index >= k_direction_face_count << (2 * k_face_coordinate_bits), index,
			(k_direction_face_count << (2 * k_face_coordinate_bits)) - 1);
		vector3f direction;
		decode_direction(index, &direction);
		normalize_inline(&direction);
		real magnitude = bitstream_read_logarithmic_real(stream, lo, hi, length_bits);
		vector3f_assign(out, magnitude * direction.i, magnitude * direction.j, magnitude * direction.k);
	}
	else
		*out = *g_real_math_zero_vector3d;
}

// Tells whether two vectors are close enough for the simulation to take them as the same.
// Two lengths below lo always match. Otherwise the directions must pass quantized_equal, which accepts
// identical direction indices or unpacked directions less than about 13 degrees apart. That is much
// wider than one step of the direction grid. The unclamped lengths must also differ
// by less than one logarithmic step. If only one length is below lo, the other must also be within
// one step of lo.
// @retail 0x195370
bool __fastcall direction_and_length_match(vector3f const *first, vector3f const *second,
	real lo, real hi, long length_bits)
{
	vector3f direction_a = *first;
	vector3f direction_b = *second;
	real magnitude_a = normalize3d(&direction_a);
	real magnitude_b = normalize3d(&direction_b);
	bool short_a = lo > magnitude_a;
	bool short_b = lo > magnitude_b;
	bool near_a = !short_a && logarithmic_reals_match(magnitude_a, lo, lo, hi, length_bits);
	bool near_b = !short_b && logarithmic_reals_match(magnitude_b, lo, lo, hi, length_bits);
	if (!short_a || !short_b)
	{
		if (short_a || short_b)
		{
			bool other_near = short_a ? near_b : near_a;
			if (!other_near)
				return false;
		}
		if (!direction_a.quantized_equal(&direction_b) || !logarithmic_reals_match(magnitude_a, magnitude_b, lo, hi, length_bits))
			return false;
	}
	return true;
}

// @flags /O2 /Gr /arch:SSE
/* The part of the bit stream that packs vectors as a direction and a length, and orientations as a direction
   and an angle. The table of icosahedron faces maps packed directions back to points in space. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "bitstream.h"
#include "bitstream_vectors.h"
#include "normalize3d.h"
#include "slot_handler.h"
#include <math.h>

#include <string.h>
#include "x87_round.h"
#include "bitstream_reading_and_writing.h"

/* The 20 faces of an icosahedron, in the order of g_icosahedron_face_planes_table: a scale, the two axes in
   the face, its normal, and one of its corners. */
s_direction_face g_icosahedron_face_frames_table[20] =
{
	{ 1.0f, { { { 0.0f, 0.0f, 1.0f } }, { { 0.934171975f, -0.356822014f, 0.0f } }, { { 0.356822014f, 0.934171975f, 0.0f } } }, { { 0.0f, 1.61803401f, -1.0f } } },
	{ 1.0f, { { { 0.0f, 0.0f, -1.0f } }, { { -0.934171975f, -0.356822014f, 0.0f } }, { { -0.356822014f, 0.934171975f, 0.0f } } }, { { 0.0f, 1.61803401f, 1.0f } } },
	{ 1.0f, { { { -0.5f, 0.809017003f, -0.309017003f } }, { { -0.866024971f, -0.467085987f, 0.178411007f } }, { { 0.0f, 0.356822014f, 0.934171975f } } }, { { 1.0f, 0.0f, 1.61803401f } } },
	{ 1.0f, { { { 0.5f, -0.809017003f, 0.309017003f } }, { { 0.645497024f, 0.110264003f, -0.755761027f } }, { { 0.57735002f, 0.57735002f, 0.57735002f } } }, { { 0.0f, 1.61803401f, 1.0f } } },
	{ 1.0f, { { { 0.5f, 0.809017003f, -0.309017003f } }, { { -0.645497024f, 0.110264003f, -0.755761027f } }, { { -0.57735002f, 0.57735002f, 0.57735002f } } }, { { -1.0f, 0.0f, 1.61803401f } } },
	{ 1.0f, { { { 0.5f, -0.809017003f, -0.309017003f } }, { { -0.866024971f, -0.467085987f, -0.178411007f } }, { { 0.0f, 0.356822014f, -0.934171975f } } }, { { 0.0f, 1.61803401f, -1.0f } } },
	{ 1.0f, { { { -0.5f, 0.809017003f, 0.309017003f } }, { { 0.645497024f, 0.110264003f, 0.755761027f } }, { { 0.57735002f, 0.57735002f, -0.57735002f } } }, { { 1.0f, 0.0f, -1.61803401f } } },
	{ 1.0f, { { { -0.5f, -0.809017003f, -0.309017003f } }, { { -0.645497024f, 0.110264003f, 0.755761027f } }, { { -0.57735002f, 0.57735002f, -0.57735002f } } }, { { 0.0f, 1.61803401f, -1.0f } } },
	{ 1.0f, { { { 0.0f, 0.0f, -1.0f } }, { { 0.934171975f, 0.356822014f, 0.0f } }, { { 0.356822014f, -0.934171975f, 0.0f } } }, { { 0.0f, -1.61803401f, 1.0f } } },
	{ 1.0f, { { { 0.0f, 0.0f, 1.0f } }, { { -0.934171975f, 0.356822014f, 0.0f } }, { { -0.356822014f, -0.934171975f, 0.0f } } }, { { 0.0f, -1.61803401f, -1.0f } } },
	{ 1.0f, { { { 0.5f, 0.809017003f, 0.309017003f } }, { { -0.866024971f, 0.467085987f, 0.178411007f } }, { { 0.0f, -0.356822014f, 0.934171975f } } }, { { 0.0f, -1.61803401f, 1.0f } } },
	{ 1.0f, { { { -0.5f, -0.809017003f, -0.309017003f } }, { { 0.645497024f, -0.110264003f, -0.755761027f } }, { { 0.57735002f, -0.57735002f, 0.57735002f } } }, { { 1.0f, 0.0f, 1.61803401f } } },
	{ 1.0f, { { { -0.5f, 0.809017003f, 0.309017003f } }, { { -0.645497024f, -0.110264003f, -0.755761027f } }, { { -0.57735002f, -0.57735002f, 0.57735002f } } }, { { 0.0f, -1.61803401f, 1.0f } } },
	{ 1.0f, { { { -0.5f, -0.809017003f, 0.309017003f } }, { { -0.866024971f, 0.467085987f, -0.178411007f } }, { { 0.0f, -0.356822014f, -0.934171975f } } }, { { 1.0f, 0.0f, -1.61803401f } } },
	{ 1.0f, { { { 0.5f, 0.809017003f, -0.309017003f } }, { { 0.645497024f, -0.110264003f, 0.755761027f } }, { { 0.57735002f, -0.57735002f, -0.57735002f } } }, { { 0.0f, -1.61803401f, -1.0f } } },
	{ 1.0f, { { { 0.5f, -0.809017003f, 0.309017003f } }, { { -0.645497024f, -0.110264003f, 0.755761027f } }, { { -0.57735002f, -0.57735002f, -0.57735002f } } }, { { -1.0f, 0.0f, -1.61803401f } } },
	{ 1.0f, { { { -0.309017003f, -0.5f, 0.809017003f } }, { { 0.178411007f, -0.866024971f, -0.467085987f } }, { { 0.934171975f, 0.0f, 0.356822014f } } }, { { 1.61803401f, 1.0f, 0.0f } } },
	{ 1.0f, { { { 0.309017003f, 0.5f, 0.809017003f } }, { { 0.178411007f, -0.866024971f, 0.467085987f } }, { { 0.934171975f, 0.0f, -0.356822014f } } }, { { 1.0f, 0.0f, -1.61803401f } } },
	{ 1.0f, { { { -0.309017003f, 0.5f, -0.809017003f } }, { { -0.178411007f, -0.866024971f, -0.467085987f } }, { { -0.934171975f, 0.0f, 0.356822014f } } }, { { -1.0f, 0.0f, 1.61803401f } } },
	{ 1.0f, { { { 0.309017003f, -0.5f, -0.809017003f } }, { { -0.178411007f, -0.866024971f, 0.467085987f } }, { { -0.934171975f, 0.0f, -0.356822014f } } }, { { -1.61803401f, 1.0f, 0.0f } } }
};

/* Brings a vector to unit length and returns its old length. One shorter than 0.0001 is kept and gives 0.
   Written this way to match the original's code. */
static __forceinline real normalize_decoded_direction(vector3f *v)
{
	real m = (real)sqrt(v->i * v->i + (v->j * v->j + v->k * v->k));
	if (!(fabs(m) < k_real_epsilon))
	{
		real inv = 1.f / m;
		v->i = inv * v->i;
		v->j = inv * v->j;
		v->k = v->k * inv;
		return m;
	}
	return 0.f;
}

// Writes one bit if there is room, and moves the position on in any case.
// @retail 0x194830
void bitstream_write_flag(s_bitstream *stream, bool value)
{
	if (stream->size_in_bytes * 8 - stream->bit_position >= 1 && value)
		stream->data[stream->bit_position / 8] |= (byte)(1 << (stream->bit_position % 8));
	stream->bit_position++;
}

// Writes a vector as its direction and its length, on a logarithmic scale from lo to hi. A vector shorter
// than lo is written as a single set bit, and one longer than hi gets the length hi.
// @retail 0x194c10
void bitstream_write_direction_and_length(s_bitstream *stream, vector3f const *vector, real lo, real hi, long bits)
{
	vector3f direction = *vector;
	real magnitude = normalize3d(&direction);
	if (magnitude > hi)
		magnitude = hi;
	if (magnitude >= lo)
	{
		bitstream_write_flag(stream, false);
		bitstream_write_direction(stream, &direction);
		bitstream_write_logarithmic_real(stream, magnitude, lo, hi, bits);
	}
	else
		bitstream_write_flag(stream, true);
}

enum
{
	k_face_coordinate_bits = 6,
	k_face_coordinate_mask = (1 << k_face_coordinate_bits) - 1,
	k_roll_angle_bits = 8
};

/* Maps two coordinates to a 64 by 64 grid in the plane of the selected icosahedron face. Each
   coordinate runs from 0 to 2, the length of an edge. The caller normalizes the result. */
static __forceinline void decode_direction(long index, vector3f *direction)
{
	direction->k = 0.f;
	direction->i = (real)(index & k_face_coordinate_mask) * (1.f / 63.f);
	direction->j = (real)((index >> k_face_coordinate_bits) & k_face_coordinate_mask) * (1.f / 63.f);
	direction->i = direction->i * 2.f;
	direction->j = direction->j * 2.f;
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

#define k_roll_angle_steps_per_radian 40.42535400390625f    /* 254 for a turn */

// A single set bit represents straight up if each forward component differs from world up by less than
// 0.0001. Otherwise a clear bit precedes the direction index. The roll angle uses 254 steps per turn
// and is measured around the direction as the reader will unpack it.
// @retail 0x194d30
void bitstream_write_forward_and_up(s_bitstream *stream, vector3f const *up, vector3f const *forward)
{
	vector3f direction;
	if (!(fabs(forward->i - g_real_math_up3d->i) < k_real_epsilon && fabs(forward->j - g_real_math_up3d->j) < k_real_epsilon && fabs(forward->k - g_real_math_up3d->k) < k_real_epsilon))
	{
		long index = direction_pack_unit_vector(forward);
		bitstream_write_flag(stream, false);
		if ((dword)index >= k_direction_limit)
		{
			char message[256];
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
	real angle = direction_get_roll_angle(&direction, up);
	bitstream_write_number(stream, real_to_long((angle - -k_pi) * k_roll_angle_steps_per_radian), k_roll_angle_bits);
}

// Reads a vector that bitstream_write_direction_and_length wrote with the same bounds and number of bits. One
// that was too short comes back as zero.
// @retail 0x195070
void bitstream_read_direction_and_length(s_bitstream *stream, vector3f *out, real lo, real hi, long bits)
{
	if (!bitstream_read_flag(stream))
	{
		long index = (long)bitstream_read_number(stream, k_direction_bits);
		vector3f direction;
		decode_direction(index, &direction);
		normalize_inline(&direction);
		real magnitude = bitstream_read_logarithmic_real(stream, lo, hi, bits);
		vector3f_assign(out, magnitude * direction.i, magnitude * direction.j, magnitude * direction.k);
	}
	else
		*out = *g_real_math_zero_vector3d;
}

// Two lengths below lo always match. Otherwise the directions must pass quantized_equal and the lengths
// must differ by less than one logarithmic step before clamping to hi. If only one length is below lo,
// the other must also be within one step of lo.
// @retail 0x195370
bool __fastcall vectors_match_when_encoded(vector3f const *a, vector3f const *b, real lo, real hi, long bits)
{
	vector3f direction_a = *a;
	vector3f direction_b = *b;
	real magnitude_a = normalize3d(&direction_a);
	real magnitude_b = normalize3d(&direction_b);
	bool short_a = lo > magnitude_a;
	bool short_b = lo > magnitude_b;
	bool near_a = !short_a && logarithmic_reals_match(magnitude_a, lo, lo, hi, bits);
	bool near_b = !short_b && logarithmic_reals_match(magnitude_b, lo, lo, hi, bits);
	if (!short_a || !short_b)
	{
		if (short_a || short_b)
		{
			bool other_near = short_a ? near_b : near_a;
			if (!other_near)
				return false;
		}
		if (!direction_a.quantized_equal(&direction_b) || !logarithmic_reals_match(magnitude_a, magnitude_b, lo, hi, bits))
			return false;
	}
	return true;
}

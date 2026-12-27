// Tests that the direction reader and the direction and length reader give the same unit vector.
// The 17 bits name a face of a solid and a point on that face. The solid has 20 faces, but the bits
// can name 32. Both readers must use the last point on face 19 for faces 20 through 31.
// @with src/bitstream_reading_and_writing.cpp

#include "../../../src/direction_dequantization.cpp"
#include "../../../src/bitstream_vectors.cpp"
#include "limits.h"

static real zero[3], up[3] = { 0.0f, 0.0f, 1.0f };
vector3f *g_real_math_zero_vector3d = (vector3f *)zero;
vector3f *g_real_math_up3d = (vector3f *)up;

real vector3f_normalize_get_length(vector3f *vector)
{
	real length = (real)sqrt(vector->i * vector->i + vector->j * vector->j + vector->k * vector->k);
	vector->i /= length;
	vector->j /= length;
	vector->k /= length;
	return length;
}

/* Returns true if the dot product is close to 1. For two unit vectors this tests whether they point
   the same way. For a vector paired with itself it tests whether its length is close to 1. */
static bool agree(vector3f const *first, vector3f const *second)
{
	real product = first->i * second->i + first->j * second->j + first->k * second->k;
	return product > 0.9999f && product < 1.0001f;
}

/* Decode both vectors and return true if both have unit length and point the same way. */
static bool decode_and_compare(dword index, vector3f *direction, vector3f *velocity)
{
	static byte packet[64];
	s_bitstream stream;

	direction_unpack_unit_vector(index, direction);
	memset(packet, 0, sizeof(packet));
	stream_set_buffer(&stream, packet, sizeof(packet));
	stream.mode = _bitstream_mode_writing;
	bitstream_write_number(&stream, 0, 1);             /* a direction and length follow */
	bitstream_write_number(&stream, index, k_direction_bits);
	bitstream_write_number(&stream, 0xff, 8);           /* the greatest length, here 1 */
	bitstream_begin_reading(&stream);
	bitstream_read_direction_and_length(&stream, velocity, 0.01f, 1.0f, 8);
	return agree(direction, direction) && agree(velocity, velocity) && agree(direction, velocity);
}

static void port_test(void)
{
	enum { INDEX_STEP = 61 };
	long const first_wrong = k_direction_face_count << k_direction_face_shift;
	vector3f direction, velocity, last;
	bool right = true, same = true;

	for (long index = 0; index < first_wrong; index += INDEX_STEP)
		right = right && decode_and_compare(index, &direction, &velocity);
	limit_check(right, "every face gives a direction of length 1, by both ways to read one");
	decode_and_compare(first_wrong - 1, &last, &velocity);
	for (long index = first_wrong; index < 1 << k_direction_bits; index += INDEX_STEP)
	{
		decode_and_compare(index, &direction, &velocity);
		same = same && agree(&direction, &last) && agree(&velocity, &last);
	}
	limit_check(same, "a face past the last one counts as the last");
}

// Tests that the direction reader and the direction and length reader give the same unit vector.
// A message packs a direction into an index of 17 bits. It names a face of a solid and a grid point in that
// face's plane. The solid has 20 faces, but the bits can name 32. Both readers must use the last grid point
// in the plane of face 19 for faces 20 through 31.
// @with src/base/bitstream_reading_and_writing.cpp

#include "../../../src/base/math/direction_dequantization.cpp"
#include "../../../src/base/bitstream_vectors.cpp"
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
static bool dot_product_near_one(vector3f const *first, vector3f const *second)
{
	real product = first->i * second->i + first->j * second->j + first->k * second->k;
	return product > 0.9999f && product < 1.0001f;
}

/* Decodes one index with both readers and returns true if both vectors have unit length and point the same way.
   direction gets the result of the direction reader. velocity gets that of the direction and length reader, for
   a length of 1. */
static bool decode_and_compare(dword index, vector3f *direction, vector3f *velocity)
{
	enum { LENGTH_BITS = 8, MAX_LENGTH_CODE = (1 << LENGTH_BITS) - 1 };
	static byte packet[64];
	s_bitstream stream;

	direction_unpack_unit_vector(index, direction);
	memset(packet, 0, sizeof(packet));
	stream_set_buffer(&stream, packet, sizeof(packet));
	stream.mode = _bitstream_mode_writing;
	stream_write_bit(&stream, false);                 /* a direction and length follow */
	bitstream_write_number(&stream, index, k_direction_bits);
	bitstream_write_number(&stream, MAX_LENGTH_CODE, LENGTH_BITS); /* the greatest length, here 1 */
	bitstream_begin_reading(&stream);
	bitstream_read_direction_and_length(&stream, velocity, 0.01f, 1.0f, LENGTH_BITS);
	return dot_product_near_one(direction, direction) && dot_product_near_one(velocity, velocity) &&
		dot_product_near_one(direction, velocity);
}

static void port_test(void)
{
	enum { INDEX_STEP = 61 };
	long const first_invalid_index = k_direction_face_count << k_direction_face_shift;
	vector3f direction, velocity, last_valid_direction;
	bool all_agree = true, all_like_the_last = true;

	for (long index = 0; index < first_invalid_index; index += INDEX_STEP)
		all_agree = all_agree && decode_and_compare(index, &direction, &velocity);
	limit_check(all_agree, "every face gives a direction of length 1, the same by both ways to read one");
	decode_and_compare(first_invalid_index - 1, &last_valid_direction, &velocity);
	for (long index = first_invalid_index; index < 1 << k_direction_bits; index += INDEX_STEP)
	{
		decode_and_compare(index, &direction, &velocity);
		all_like_the_last = all_like_the_last && dot_product_near_one(&direction, &last_valid_direction) &&
			dot_product_near_one(&velocity, &last_valid_direction);
	}
	limit_check(all_like_the_last, "a face past the last one counts as the last");
}

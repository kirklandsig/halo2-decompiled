// Check that three more 3D normalization routines and the 2D length and normalization routines
// give the console's results. All three 3D routines use the same inputs as unit_vector.cpp.
// The 2D routines use a separate set.

#include "../../../src/base/math/polygon_clip_and_projection.cpp"
#include "../../../include/base/math/normalize3d.h"
#include "../../../include/base/math/point2f_normalize.h"
#include "../../../include/base/math/vector_magnitudes.h"
#include "check.h"
#include "unit_vectors.h"

static real port_with_fallback(vector3f *v)
{
	static vector3f const fallback = { 0.0f, 0.0f, 0.0f };
	return vector3f_normalize_or_default(v, &fallback);
}

static void port_test(void)
{
	/* Each row holds x, y, the expected length and the two normalized coordinates as float bits. */
	static unsigned long const pairs[][5] =
	{
		{ 0x3ee45d47, 0x3f7d58fd, 0x3f8af1dc, 0x3ed26040, 0x3f69642a },
		{ 0x3f52a01e, 0xbec301e2, 0x3f681967, 0x3f6850a0, 0xbed716ab },
		{ 0x3e9b0c60, 0x3e341c5b, 0x3eb34dd9, 0x3f5d5e7a, 0x3f00936c },
		{ 0xbec0abe2, 0xbf1598d1, 0x3f31ee9b, 0xbf0a9a67, 0xbf573b9a },
		{ 0x3cc2d53b, 0x3f5e497b, 0x3f5e5ed3, 0x3ce04c48, 0x3f7fe76e },
		{ 0x3e7c7268, 0xbf596866, 0x3f62620a, 0x3e8ebca6, 0xbf75d9c5 },
		{ 0x3f240b78, 0x3ee75f40, 0x3f48bbc9, 0x3f5135c5, 0x3f138979 },
		{ 0x3e9c946c, 0xbee8588b, 0x3f0c1745, 0x3f0f10d6, 0xbf544aed },
	};
	int const pair_count = NUMBEROF(pairs);
	int wrong_normalizations = 0, wrong_magnitudes = 0;

	port_normal(port_with_fallback, "a vector made unit length, or the fallback");
	port_normal(normalize3d, "the shared header's copy");
	port_normal(normalize_inline, "the copy for files that expand it");

	for (int i = 0; i < pair_count; i++)
	{
		point2f p = *(point2f const *)pairs[i];
		real volatile length = magnitude2d((vector2f const *)pairs[i]);
		wrong_magnitudes += *(unsigned long *)&length != pairs[i][2];
		length = planar_normalize(&p);
		wrong_normalizations += *(unsigned long *)&length != pairs[i][2] || memcmp(&p, &pairs[i][3], sizeof(p));
	}
	printf("%d and %d of %d pairs otherwise than the console's\n", wrong_normalizations, wrong_magnitudes, pair_count);
	port_check(!wrong_normalizations && !wrong_magnitudes, "the same in a plane");
}

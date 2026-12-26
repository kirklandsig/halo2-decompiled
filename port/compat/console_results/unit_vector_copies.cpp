// Check the other routines that turn a vector into a unit vector.
// Use the same inputs for all three 3D routines and a separate set for 2D.

#include "../../../src/polygon_clip_and_projection.cpp"
#include "../../../include/normalize3d.h"
#include "../../../include/point2f_normalize.h"
#include "../../../include/vector_magnitudes.h"
#include "check.h"
#include "unit_vectors.h"

static real port_with_fallback(vector3f *v)
{
	static vector3f const fallback = { 0.0f, 0.0f, 0.0f };
	return vector3f_normalize_or_default(v, &fallback);
}

static real port_shared(vector3f *v) { return normalize3d(v); }
static real port_inline(vector3f *v) { return normalize_inline(v); }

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
	int wrong_normalizations = 0, wrong_magnitudes = 0;

	port_normal(port_with_fallback, "a vector made unit length, or the fallback");
	port_normal(port_shared, "the shared header's copy");
	port_normal(port_inline, "the copy for files that expand it");

	for (int i = 0; i < (int)(sizeof(pairs) / sizeof(pairs[0])); i++)
	{
		point2f p = *(point2f const *)pairs[i];
		real volatile length = magnitude2d((vector2f const *)pairs[i]);
		wrong_magnitudes += *(unsigned long *)&length != pairs[i][2];
		length = planar_normalize(&p);
		wrong_normalizations += *(unsigned long *)&length != pairs[i][2] || memcmp(&p, &pairs[i][3], sizeof(p));
	}
	printf("%d and %d of 8 pairs otherwise than the console's\n", wrong_normalizations, wrong_magnitudes);
	port_check(!wrong_normalizations && !wrong_magnitudes, "the same in a plane");
}

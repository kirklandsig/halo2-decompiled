// Checks the closest points on two line segments against the console's results.
// Compares the endpoint flags, the x component of the offset and the squared distance.

#include "base_definitions.h"
#include "../../../src/physics_library/contacts/physlib_segment_closest_points.cpp"
#include <string.h>
#include "check.h"

static void port_test(void)
{
	/* Each segment supplies a start and a vector to its end. The console results are the endpoint
	   flags, the signed x offset from the second closest point to the first, and the squared
	   distance between the points in three dimensions. Zero flags mean that neither point
	   needs to be clamped to an endpoint. */
	static struct { unsigned long given[12]; int flags; unsigned long offset_x, distance_squared; } const pairs[] =
	{
		{ { 0x3f0377b6, 0xbe8857bc, 0xbf78c566, 0x3ecfae30, 0x3f4cee7c, 0x3c7e2480,
		  0x3e0097e0, 0x3f0bd0c2, 0xbe45da98, 0x3f1f015a, 0xbf71932c, 0x3ea8adb4 }, 0, 0x3e92e5e2, 0x3f6bd8c4 },
		{ { 0xbe9b94d8, 0xbf068d52, 0x3ec6f9d0, 0x3d834a20, 0xbf6a7df0, 0xbc02a900,
		  0x3e1f95b0, 0xbf031e22, 0x3f166304, 0xbf5daebe, 0xbf64a734, 0x3eb81d88 }, 0, 0xbe056d7c, 0x3e007822 },
		{ { 0xbef8390c, 0xbe43d1b0, 0x3dd5bea0, 0x3f6df586, 0x3f0d5a9a, 0x3f77dcb0,
		  0x3e53bfb8, 0xbf6e4344, 0x3df16cb0, 0xbd80c8e0, 0xbcd5d740, 0x3ec60640 }, 0, 0xbef8f898, 0x3f783416 },
		{ { 0x3f5dc9ee, 0x3f1f5d84, 0xbe0863b8, 0xbec2acc4, 0xbe8d1440, 0x3f4fbd30,
		  0x3e5ef1e8, 0x3ef69bcc, 0xbf2e1d54, 0x3f4376f4, 0xbe625f78, 0x3f0b3a5a }, 0, 0x3c3a47c0, 0x3de9d93f },
		{ { 0x3d8e29b0, 0x3e942138, 0x3e58d718, 0xbf6292b4, 0xbf679fce, 0x3d9adf20,
		  0xbf0fd5e4, 0x3f39ab90, 0xbf1df936, 0x3f7a4d04, 0xbf1bb290, 0xbf21cc40 }, 0, 0x3ed53d6e, 0x3f99ad27 },
		{ { 0x3f5dc4f6, 0x3ea5cdc0, 0x3f1922b0, 0xbf16f54e, 0x3f08f5d6, 0xbf0b5944,
		  0x3e5fea28, 0x3f2f6ea8, 0x3d81f490, 0x3f1b2bb0, 0x3b8bd100, 0x3f4cbdcc }, 0, 0x3d94b4f8, 0x3c1198db }
	};
	int const pair_count = NUMBEROF(pairs);
	int wrong = 0;

	for (int i = 0; i < pair_count; i++)
	{
		__m128 given[4];
		s_physlib_segment_closest_points closest;
		memset(given, 0, sizeof(given));
		for (int j = 0; j < NUMBEROF(given); j++)
			memcpy(&given[j], &pairs[i].given[3 * j], 3 * sizeof(float));
		int flags = physlib_segments_find_closest_points(&given[0], &given[1], &given[2], &given[3], &closest);
		wrong += flags != pairs[i].flags || memcmp(&closest.offset, &pairs[i].offset_x, sizeof(pairs[i].offset_x)) != 0 ||
			memcmp(&closest.distance_squared, &pairs[i].distance_squared, sizeof(pairs[i].distance_squared)) != 0;
	}
	printf("%d of %d pairs otherwise than the console's\n", wrong, pair_count);
	port_check(!wrong, "the nearest points of two edges");
}

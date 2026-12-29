// Check a point's squared distance from a segment. The console sums the segment's squared components
// in y, z, x order and the projection's products in x, z, y order. The port adds them in source order without
// optimization. In the optimized build port/compat/float_order.py chooses the order, which still differs.
// For each row, allowed gives the number of steps the squared distance may differ in its last digit.

#include "../../../src/base/math/quaternion_and_segment_math.cpp"
#include "check.h"

static void port_test(void)
{
	/* Each row holds the point, segment start, vector from start to end and expected squared distance. */
	static unsigned long const distances[][10] =
	{
		{ 0x40e084ee, 0x40d38ac2, 0x3fcfc088, 0x40c9bc9e, 0xc0c6fa6c, 0x3f004180,
		  0x4055e64c, 0x40e58940, 0xc0d8ae9a, 0x42c1c376 },
		{ 0xbfe1e038, 0xc0eb2b1a, 0xbfd7d230, 0x40cee7ca, 0xc08e8f6a, 0xc0f2afb0,
		  0xc0f423e6, 0xc0db2ef4, 0x40900136, 0x417dce69 },
		{ 0x407f1180, 0x3fdb2d98, 0xc0f173d8, 0x408ab348, 0x40bf6d46, 0xc0c48bca,
		  0x406644c8, 0xc0376a14, 0x4035f140, 0x41953398 },
		{ 0xc0ac231c, 0xc0b66a06, 0xc0d8ae4a, 0xbf868180, 0xc0b9152e, 0xc0f89474,
		  0xc0ed6ace, 0xbe555880, 0x3fc24428, 0x3d5dbcb1 },
		{ 0x408d2b5e, 0xc0062130, 0x4074b898, 0xc0a505ba, 0x3f2c06f0, 0x40aa5db4,
		  0x409eb016, 0xc0bd4c28, 0x40c7edc2, 0x428eced4 },
		{ 0xbf7d17d0, 0xbd8e0d00, 0xc04eddd8, 0xc0ac7c64, 0xbfcc0e10, 0x40e6ed94,
		  0xc0e3453c, 0xbf64e890, 0xc063fe74, 0x43028b89 }
	};
	static int const allowed[] = { 1, 3, 1, 2, 1, 1 };
	int const rows = NUMBEROF(distances);
	int wrong = 0;

	for (int i = 0; i < rows; i++)
	{
		real squared = point_to_segment_distance_squared((point3f const *)distances[i],
			(point3f const *)&distances[i][3], (vector3f const *)&distances[i][6]);
		wrong += !port_same(&squared, (real const *)&distances[i][9], &allowed[i], 1);
	}
	printf("%d of %d distances otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "a point's distance from a segment");
}

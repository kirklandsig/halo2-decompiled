// Check the grid coordinates of both box corners and a sphere's centre before the collision tree walk.
// The console rounds each scaled coordinate to float once, then converts it to an integer in assembly.
// @only -O2: without optimization every step is rounded, and 8 of the 12 queries give different grid coordinates.

#include "../../../src/havok_surface_tree_queries.cpp"
#include <string.h>
#include "check.h"

static void port_test(void)
{
	/* Each row holds the grid origin and scale, then the lower and upper corners.
	   The expected grid coordinates have the opposite order, upper first. */
	static struct { unsigned long grid[4], bounds[6]; long cells[6]; } const boxes[] =
	{
		{ { 0xc2a1815c, 0xc21fd3be, 0xc211a2e2, 0x441b406b },
		  { 0xbf836b84, 0x40e04af7, 0xc0e5f68c, 0xbe931bb0, 0x40e6df30, 0xc0e131f8 },
		  { 0x0000c331, 0x0000726d, 0x0000473f, 0x0000c165, 0x000071ed, 0x000046e3 } },
		{ { 0xc1f40a9e, 0xc1a25e20, 0xc1f708ca, 0x44357c64 },
		  { 0x4114e466, 0xc00deaf0, 0x3fd145b6, 0x411cdf6d, 0xbfb15f27, 0x4026b516 },
		  { 0x0000724e, 0x0000359f, 0x00005ef3, 0x000070e4, 0x00003343, 0x00005c32 } },
		{ { 0xc288d9a8, 0xc234ccaf, 0xc20b07be, 0x440d6771 },
		  { 0x3f0bad30, 0x4113a1fe, 0xbf45a6e8, 0x3f50b6e6, 0x411dafc0, 0xbcaff380 },
		  { 0x000098fa, 0x000079a3, 0x00004cbe, 0x00009862, 0x00007840, 0x00004b16 } },
		{ { 0xc27e84c3, 0xc229dbed, 0xc146fcdc, 0x442d31af },
		  { 0xc0930de4, 0xc102dd87, 0xc0584c4e, 0xc08fd383, 0xc0e9a2a6, 0xc04b7adc },
		  { 0x0000a006, 0x00005f28, 0x0000190c, 0x00009fc1, 0x00005cc7, 0x00001882 } },
		{ { 0xc22b67fc, 0xc24527e8, 0xc1860c40, 0x4416ee61 },
		  { 0x3f21d5c4, 0x409f24ee, 0xc04beb4d, 0x3f8c0752, 0x40a10e1e, 0xc0132c62 },
		  { 0x000067a2, 0x0000801a, 0x00002217, 0x0000668b, 0x00007ff6, 0x00001fff } },
		{ { 0xc2b18a6b, 0xc2989000, 0xc28abe9e, 0x440c0036 },
		  { 0x40ffdad6, 0xc0881618, 0x408996f0, 0x41033690, 0xc06eff94, 0x409cb115 },
		  { 0x0000d41f, 0x00009eb2, 0x0000a276, 0x0000d3ac, 0x00009d8f, 0x0000a128 } }
	};
	int wrong = 0;

	for (int i = 0; i < 6; i++)
	{
		/* a tree whose first command ends the walk */
		static __m128 port_tree[8], port_box[8], port_sphere[8];
		c_havok_tree_bounds_query *box = (c_havok_tree_bounds_query *)port_box;
		c_havok_tree_sphere_query *sphere = (c_havok_tree_sphere_query *)port_sphere;
		s_query_bounds bounds;
		__m128 centre;
		memset(&bounds, 0, sizeof(bounds));
		memset(&centre, 0, sizeof(centre));
		memcpy(port_tree, boxes[i].grid, 16);
		memcpy(&bounds.minimum, &boxes[i].bounds[0], 12);
		memcpy(&bounds.maximum, &boxes[i].bounds[3], 12);
		/* Centre the zero-radius sphere at the lower corner so both queries use the same coordinates. */
		memcpy(&centre, &boxes[i].bounds[0], 12);

		box->havok_tree_query_bounds(port_tree, &bounds, 0);
		sphere->havok_tree_query_sphere(port_tree, &centre, 0);
		wrong += memcmp(box->upper, &boxes[i].cells[0], 12) != 0 ||
			memcmp(box->lower, &boxes[i].cells[3], 12) != 0;
		wrong += memcmp(sphere->centre, &boxes[i].cells[3], 12) != 0;
	}
	printf("%d of 12 places in other cells than on the console\n", wrong);
	port_check(!wrong, "the cells a box and a sphere touch");
}

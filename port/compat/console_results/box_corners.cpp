// port/compat/console_results/box_corners.cpp: a box's corners from its 16-bit places
// (src/havok_sweep_box_bounds.cpp).

#include "../../../src/havok_sweep_box_bounds.cpp"
#include "check.h"

static void port_test(void)
{
	/* the places on the three axes, and the corner the console gives for scales
	   of 327.67, 51.3 and 1021.7: a place times the scale's inverse. The first
	   two inverses stay on the float unit, the third is rounded to a real. */
	static struct { unsigned short place[3]; unsigned long corner[3]; } const boxes[] =
	{
		{ { 17135, 62402, 14207 }, { 0x42512c82, 0x44980d3a, 0x415e7bee } },
		{ { 57523, 47133, 18059 }, { 0x432f8d37, 0x4465b168, 0x418d674f } },
		{ { 64892, 23835, 31769 }, { 0x43460a6c, 0x43e84f59, 0x41f8c109 } },
		{ { 62789, 19432, 7867 }, { 0x433f9f67, 0x43bd654e, 0x40f665ae } },
		{ { 32151, 2838, 7500 }, { 0x42c43d78, 0x425d495c, 0x40eae712 } },
		{ { 27609, 33160, 23439 }, { 0x42a88461, 0x44219934, 0x41b78788 } }
	};
	static __m128 port_sweep[sizeof(c_havok_axis_sweep) / 16 + 1];
	c_havok_axis_sweep *sweep = (c_havok_axis_sweep *)port_sweep;
	static s_havok_sweep_endpoint ends[3][2];
	s_havok_sweep_box element;
	s_havok_sweep_bounds bounds;
	int wrong = 0;

	sweep->scale.m128_f32[0] = 327.67f;
	sweep->scale.m128_f32[1] = 51.3f;
	sweep->scale.m128_f32[2] = 1021.7f;
	for (int i = 0; i < 3; i++)
		sweep->axes[i].data = ends[i];
	for (int i = 0; i < 6; i++)
		element.slots[i] = i == 2 || i == 3 || i == 5;
	for (int i = 0; i < 6; i++)
	{
		for (int j = 0; j < 3; j++)
			ends[j][0].value = ends[j][1].value = boxes[i].place[j];
		sweep->havok_sweep_get_box_bounds(&element, &bounds);
		wrong += memcmp(&bounds.lower, boxes[i].corner, 12) || memcmp(&bounds.upper, boxes[i].corner, 12);
	}
	printf("%d of 6 boxes otherwise than the console's\n", wrong);
	port_check(!wrong, "a box's corners from its places");
}

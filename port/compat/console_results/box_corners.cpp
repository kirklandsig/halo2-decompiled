// Checks the box corners recovered from 16-bit coordinates. The console rounds only the third inverse scale
// to a float before multiplying.

#include "../../../src/physics_library/overlaps/physlib_sweep_box_bounds.cpp"
#include "check.h"

static void port_test(void)
{
	/* Each row holds a box's 16-bit x, y and z coordinates and the console's world coordinates as float bits. */
	static struct { unsigned short place[3]; unsigned long corner[3]; } const boxes[] =
	{
		{ { 17135, 62402, 14207 }, { 0x42512c82, 0x44980d3a, 0x415e7bee } },
		{ { 57523, 47133, 18059 }, { 0x432f8d37, 0x4465b168, 0x418d674f } },
		{ { 64892, 23835, 31769 }, { 0x43460a6c, 0x43e84f59, 0x41f8c109 } },
		{ { 62789, 19432, 7867 }, { 0x433f9f67, 0x43bd654e, 0x40f665ae } },
		{ { 32151, 2838, 7500 }, { 0x42c43d78, 0x425d495c, 0x40eae712 } },
		{ { 27609, 33160, 23439 }, { 0x42a88461, 0x44219934, 0x41b78788 } }
	};
	alignas(c_physlib_axis_sweep) static byte port_sweep[sizeof(c_physlib_axis_sweep)];
	c_physlib_axis_sweep *sweep = (c_physlib_axis_sweep *)port_sweep;
	static s_physlib_sweep_endpoint ends[k_physlib_sweep_axis_count][2];
	s_physlib_sweep_box element = {};
	s_physlib_bounds bounds;
	int const rows = NUMBEROF(boxes);
	int wrong = 0;

	sweep->scale.m128_f32[0] = 327.67f;
	sweep->scale.m128_f32[1] = 51.3f;
	sweep->scale.m128_f32[2] = 1021.7f;
	for (int i = 0; i < k_physlib_sweep_axis_count; i++)
		sweep->axes[i].data = ends[i];
	/* Lower slots select endpoint zero. */
	element.slots[_physlib_sweep_slot_upper_x] = 1;
	element.slots[_physlib_sweep_slot_upper_y] = 1;
	element.slots[_physlib_sweep_slot_upper_z] = 1;

	/* Give both endpoints the same value so both corners must match the same result. */
	for (int i = 0; i < rows; i++)
	{
		for (int j = 0; j < k_physlib_sweep_axis_count; j++)
			ends[j][0].value = ends[j][1].value = boxes[i].place[j];
		sweep->physlib_sweep_get_box_bounds(&element, &bounds);
		wrong += memcmp(&bounds.lower, boxes[i].corner, sizeof(boxes[i].corner)) ||
			memcmp(&bounds.upper, boxes[i].corner, sizeof(boxes[i].corner));
	}
	printf("%d of %d boxes otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "a box's corners from its places");
}

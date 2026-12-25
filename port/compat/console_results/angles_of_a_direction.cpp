// port/compat/console_results/angles_of_a_direction.cpp: a direction's two angles
// (src/quaternion_and_segment_math.cpp).

#include "../../../src/quaternion_and_segment_math.cpp"
#include "check.h"

static void port_test(void)
{
	/* a direction, and its angle above the horizon: the root under the angle
	   reaches the arc tangent without being rounded to a real */
	static unsigned long const directions[][4] =
	{
		{ 0x3f6288d8, 0x3ef5a7f9, 0x3f583afb, 0x3f32b90f },
		{ 0x3e708af2, 0xbf3f2147, 0xbf7f175e, 0xbf67ac8f },
		{ 0x3f3e28c3, 0xbf14c222, 0xbf11ac74, 0xbf0afb35 },
		{ 0xbf172724, 0x3f61c79b, 0x3ec337a4, 0x3eb09505 },
		{ 0xbf5ea602, 0xbecb6885, 0x3e532b56, 0x3e5984dd },
		{ 0xbec29a63, 0x3f2314cd, 0xbd1dbc45, 0xbd54721e }
	};
	int wrong = 0;

	for (int i = 0; i < 6; i++)
	{
		vector2f angles;
		vector3f_get_yaw_and_pitch(&angles, (vector3f const *)directions[i]);
		wrong += memcmp(&angles.j, &directions[i][3], 4) != 0;
	}
	printf("%d of 6 angles otherwise than the console's\n", wrong);
	port_check(!wrong, "a direction's angle above the horizon");
}

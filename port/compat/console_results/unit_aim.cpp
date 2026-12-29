// Check one tick of a unit's turn toward its desired aim.
// Compare both direction and turning speed with the console's results.

#include "../../../src/characters/unit_object_type.cpp"
#include "../../../src/base/math/clamped_arccosine.cpp"
#include "../../../src/characters/unit_turn_motion.cpp"
#include "check.h"
#include "unit_aim.h"

static void port_test(void)
{
	/* Each row starts with the current aim, desired aim and angular velocity.
	   The expected aim and angular velocity follow, after 1/30 second at a maximum speed
	   of 3 and acceleration of 20. The limits below give the right, left, down and up
	   angles in radians. The horizontal range allows a full turn. */
	static struct { unsigned long given[9], after[6]; } const turns[] =
	{
		{ { 0xbf33eeaf, 0xbf3560ed, 0x3d818702, 0xbf42f72b, 0xbf239901, 0xbddc94e0, 0xbc86b280, 0x3e460970, 0x3ec4d020 },
		  { 0xbf33a3d8, 0xbf35cd77, 0x3d69aab4, 0x3eb7982c, 0xbec0a659, 0xbe8be9d4 } },
		{ { 0xbe5cb288, 0x3f74ecce, 0xbe482421, 0xbcf2a624, 0x3f7e47d6, 0xbde51117, 0xbe9de8f0, 0xb99e2000, 0xbf59d1f4 },
		  { 0xbe3653d5, 0x3f76f186, 0xbe471648, 0x3ecedafc, 0xbe5f20a8, 0xbfb9bdec } },
		{ { 0xbe1a6672, 0x3f4ae744, 0xbf173fbd, 0xbd8c7890, 0x3f5be326, 0xbf01e99b, 0xbe6a8b40, 0xbf968ba8, 0xbe305420 },
		  { 0xbdfdb225, 0x3f4b9e53, 0xbf17e341, 0x3e9b992c, 0xbee1dcdf, 0xbf27a33a } },
		{ { 0x3f2b03d8, 0xbf0a5fd5, 0xbf02edd3, 0x3f371843, 0xbec4bac1, 0xbf157462, 0xbfc31524, 0xbec47978, 0x3fbfc4f2 },
		  { 0x3f3267b4, 0xbf073431, 0xbef86a51, 0xbc91bbb5, 0xbf334187, 0x3f3c9585 } },
		{ { 0x3f5d0100, 0x3effa783, 0x3d966921, 0x3f5c8303, 0x3eee4187, 0x3e509458, 0xbeedc3d8, 0x3f9105b2, 0x3fa68c90 },
		  { 0x3f592f44, 0x3f070c90, 0x3d356e20, 0xbe9eae25, 0x3ee46013, 0x3f1faa9c } },
		{ { 0xbe8e90f6, 0xbf523d01, 0x3efefca1, 0xbe59c835, 0xbf6153c8, 0x3ed93fce, 0x3f21ee3c, 0xbff4c5d4, 0xbf17a774 },
		  { 0xbea1d9b0, 0xbf5436dc, 0x3eec3d2c, 0x3f863391, 0xbf40bd90, 0xbf22647f } }
	};
	/* How many steps of the last digit each number may differ by in a build without optimization, where the port rounds
	   steps of the turn that the console keeps. The speed comes from the arc cosine of a dot product close to 1, which
	   turns one step of the product into hundreds of steps of the speed. The fourth row allows for that. */
	static int const allowed[][6] =
	{
		{ 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, PORT_UNOPTIMIZED(1), PORT_UNOPTIMIZED(2), PORT_UNOPTIMIZED(1) },
		{ 0, 0, 0, PORT_UNOPTIMIZED(1), PORT_UNOPTIMIZED(1), 0 },
		{ 0, 0, 0, PORT_UNOPTIMIZED(496), PORT_UNOPTIMIZED(610), PORT_UNOPTIMIZED(642) },
		{ 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0 }
	};
	static real const limits[k_aim_limit_count] = { -k_unit_half_turn, k_unit_half_turn, -1.4f, 1.4f };
	int const count = NUMBEROF(turns);
	int wrong = 0;

	for (int i = 0; i < count; i++)
	{
		vector3f after[2];
		memcpy(&after[0], &turns[i].given[0], sizeof(after[0]));
		memcpy(&after[1], &turns[i].given[6], sizeof(after[1]));
		unit_turn_direction_within_limits(NULL, &after[0], (vector3f const *)&turns[i].given[3],
			1.0f / 30.0f, &after[1], limits, 3.0f, 20.0f);
		wrong += !port_same(after[0].n, (real const *)turns[i].after, allowed[i], NUMBEROF(turns[i].after));
	}
	printf("%d of %d turns otherwise than the console's\n", wrong, count);
	port_check(!wrong, "a unit's aim turned toward the direction it wants");
}

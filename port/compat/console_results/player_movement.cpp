// Check how the game limits diagonal movement to full speed. Compare both horizontal components with the console
// after scaling. The stand-ins below keep the player facing along x and leave every vector as it is, so scaling
// alone changes the two components.

#include "../../../src/players/player_interaction.cpp"
#include "check.h"
#include "players.h"

static vector3f port_ahead = { 1.0f, 0.0f, 0.0f };
vector3f *g_real_math_forward3d = &port_ahead;
byte player_is_walking(long) { return 1; }
real vector3f_normalize_get_length(vector3f *) { return 1.0f; }
void unit_snap_facing_to_axis(vector3f const *, vector3f const *direction, vector3f const *, bool,
	vector3f *result, short *)
{
	*result = *direction;
}

static void port_test(void)
{
	/* Each row holds the two stick components before and after scaling to unit length.
	   The console keeps the square root and its reciprocal unrounded. */
	static unsigned long const sticks[][4] =
	{
		{ 0xbf43e5b2, 0x3fa5afc1, 0xbf0246ec, 0x3f5c5f47 },
		{ 0xbf85ec4a, 0x3f12d012, 0xbf607d28, 0x3ef6186d },
		{ 0xbf94ab6b, 0xbf3508c8, 0xbf5aa8fa, 0xbf052175 },
		{ 0x3fb2e33e, 0xbf504dc4, 0x3f5d3c0d, 0xbf00ce9d },
		{ 0xbf5c9be3, 0x3f6ceaeb, 0xbf2e74bf, 0x3f3b5a55 },
		{ 0xbe845f83, 0x3f90198f, 0xbe65334c, 0x3f798142 }
	};
	int const movement_count = NUMBEROF(sticks);
	int wrong = 0;

	port_make_player(0);
	for (int i = 0; i < movement_count; i++)
	{
		vector3f movement = { 0.0f, 0.0f, 0.0f }, facing, scaled_movement;
		memcpy(&movement, sticks[i], sizeof(movement.xy));
		player_align_facing_to_movement(0, &port_ahead, &movement, &facing, &scaled_movement);
		wrong += memcmp(&scaled_movement, &sticks[i][2], sizeof(scaled_movement.xy)) != 0;
	}
	printf("%d of %d movements otherwise than the console's\n", wrong, movement_count);
	port_check(!wrong, "a player's movement held to full speed");
}

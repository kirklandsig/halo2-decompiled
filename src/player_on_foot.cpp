// @flags /O2 /arch:SSE /Gr
/* Tells whether a player is walking, for the code that turns the facing of the player to the movement. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "player_on_foot.h"
#include "biped_airborne.h"

struct s_player_unit_state
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0x21c - 0x30];
};

struct s_unit_motion_state
{
	byte unknown00[0x14];
	long parent_index;
	byte unknown18[0x3dc - 0x18];
	byte state;
};

struct s_unit_motion_header
{
	byte unknown00[3];
	byte type;
	byte unknown04[4];
	s_unit_motion_state *unit;
};

// Tells whether the player has a biped that stands or walks on its own: it has no parent object, is in state
// 1 and is not in the air.
// @retail 0x150380
byte player_is_walking(long player_index)
{
	s_player_unit_state *player = (s_player_unit_state *)g_player_records->data + (player_index & 0xffff);
	byte result = 0;

	if (player->unit_index != NONE)
	{
		s_unit_motion_header *header = (s_unit_motion_header *)g_object_headers->data + (player->unit_index & 0xffff);
		if ((1 << header->type) & k_object_biped_flag)
		{
			s_unit_motion_state *unit = header->unit;
			result = unit->parent_index == NONE && unit->state == 1 && !biped_is_airborne(player->unit_index);
		}
	}
	return result;
}

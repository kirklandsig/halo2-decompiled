// @flags /O2 /arch:SSE /Gr
/* Tells whether a player is walking, for the code that turns the facing of the player to the movement. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "player_on_foot.h"
#include "biped_airborne.h"
#include "player_datum.h"
#include "unit_record.h"

// Standing still also counts as long as the biped is on foot.
// @retail 0x150380
byte player_is_walking(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	byte result = 0;

	if (player->unit_index != NONE)
	{
		s_object_header_datum *header =
			(s_object_header_datum *)g_object_headers->data + (player->unit_index & 0xffff);
		if ((1 << header->type) & k_object_biped_flag)
		{
			s_biped_record *biped = (s_biped_record *)header->object;
			result = biped->parent_index == NONE && biped->physics_mode == _biped_physics_walking &&
				!biped_is_airborne(player->unit_index);
		}
	}
	return result;
}

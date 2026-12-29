// @flags /O2 /arch:SSE /Gr
/* Tells whether a player goes on foot. Only then does player_align_facing_to_movement (player_interaction.cpp)
   turn the player to face along or across the direction of travel. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "player_on_foot.h"
#include "biped_airborne.h"
#include "player_datum.h"
#include "unit_record.h"

// Tests whether the player's biped is on foot, in walking mode and not airborne.
// Standing still counts, as can a brief loss of ground contact before biped_is_airborne's delay expires.
// @retail 0x150380
byte player_is_walking(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	byte result = 0;

	if (player->unit_index != NONE)
	{
		s_object_header_datum *header =
			(s_object_header_datum *)g_object_headers->data + (player->unit_index & k_object_pool_index_mask);
		if ((1 << header->type) & k_object_biped_flag)
		{
			s_biped_record *biped = (s_biped_record *)header->object;
			result = biped->parent_index == NONE && biped->physics_mode == _biped_physics_walking &&
				!biped_is_airborne(player->unit_index);
		}
	}
	return result;
}

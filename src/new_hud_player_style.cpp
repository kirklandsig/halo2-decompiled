// @flags /O1 /Gr
/* NEW_HUD_PLAYER_STYLE.CPP: whether a local player's player is of the kind that
   shows the second marker color */

#include "base_definitions.h"
#include "globals.h"

long player_get_index(long local_player_index);

/* a player, as the test reads it */
struct s_new_hud_player_type
{
	byte unknown00[0x88];
	byte type;
	byte unknown89[0x21c - 0x89];
};

// Checks whether the local player uses the alternate HUD colors and widget set.
// @retail 0x22acb4
bool new_hud_is_alternate_style(long local_player_index)
{
	long player_index = player_get_index(local_player_index);
	bool result = false;

	if (player_index != NONE)
	{
		s_new_hud_player_type *player = (s_new_hud_player_type *)(g_player_records->data + (player_index & 0xffff) * 0x21c);

		if (player->type == 1 || player->type == 3)
		{
			result = true;
		}
	}
	return result;
}

// @flags /O1 /Gr
/* Tells which of the two hud styles a local player sees. The player's model selects it, and it selects the
   colors, images and sounds of the hud. */

#include "base_definitions.h"
#include "globals.h"
#include "new_hud_player_style.h"
#include "local_player_lookup.h"

/* the parts of a player record read here */
struct s_new_hud_player_type
{
	byte unknown00[0x88];
	byte type;
	byte unknown89[0x21c - 0x89];
};

// Tells if a local player sees the second hud style, which belongs to the player models 1 and 3.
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

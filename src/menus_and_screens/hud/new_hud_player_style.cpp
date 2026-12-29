// @flags /O1 /Gr
/* Tells which of the two hud styles a local player sees. The player's model selects it, and it selects the
   colors, images and sounds of the hud. */

#include "base_definitions.h"
#include "globals.h"
#include "player_datum.h"
#include "new_hud_player_style.h"
#include "local_player_lookup.h"

/* Representations 1 and 3 are the same character in the two sets of player models.
   first_person_representation_for_game maps 1 to 3 in multiplayer. */
enum
{
	k_first_alternate_style_model = 1,
	k_second_alternate_style_model = 3
};

// Tells if a local player sees the second hud style.
// @retail 0x22acb4
bool new_hud_is_alternate_style(long local_player_index)
{
	long player_index = player_get_index(local_player_index);
	bool result = false;

	if (player_index != NONE)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);

		if (player->settings.representation_index == k_first_alternate_style_model ||
			player->settings.representation_index == k_second_alternate_style_model)
		{
			result = true;
		}
	}
	return result;
}

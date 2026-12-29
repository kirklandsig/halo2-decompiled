// @flags /O2 /arch:SSE /Gr
/* Changes the inverted look setting in the profile of the first local player, for the scripts. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "main_requests.h"
#include "local_players.h"
#include "player_datum.h"
#include "player_slots.h"
#include "player_profile_storage.h"

void __stdcall player_slot_change_profile(long index, s_player_profile *profile, long profile_index);

#pragma inline_depth(0)
// Turns inverted look on or off in the first local player's profile and requests a save.
// A signed-out slot ignores the change, but the save request still goes through.
// Reading the argument's address is there to match the original's code.
// @retail 0x187df0 standard
void __stdcall player_profile_set_invert_look(bool is_inverted)
{
	(void)&is_inverted;
	__declspec(align(8)) s_player_profile settings;
	long user_index = NONE;
	for (long i = 0; i < k_local_player_limit; i++)
	{
		if (g_local_player_assignments->players_by_user[i] != NONE)
		{
			user_index = i;
			break;
		}
	}
	if (user_index != NONE)
	{
		long player_index = g_local_player_assignments->players_by_user[user_index];
		long slot_index = PLAYER_DATUM_AT(player_index)->controller_index;
		if (slot_index != NONE)
		{
			s_player_slot_view *slot = (s_player_slot_view *)g_player_slots + slot_index;
			long saved_profile_index;
			if (slot && (slot->flags & _player_slot_flag_signed_in))
			{
				memcpy(&settings, &slot->profile, sizeof(settings));
				saved_profile_index = slot->profile_index;
			}
			else
			{
				memset(&settings, 0, sizeof(settings));
				saved_profile_index = NONE;
			}
			if (is_inverted)
				settings.controller_flags |= (long)k_profile_invert_look_flag;
			else
				settings.controller_flags &= ~(long)k_profile_invert_look_flag;
			player_slot_change_profile(slot_index, &settings, saved_profile_index);
			main_request_profile_save();
		}
	}
}
#pragma inline_depth(255)

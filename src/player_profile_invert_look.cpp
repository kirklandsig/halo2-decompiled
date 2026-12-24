// @flags /O2 /arch:SSE /Gr
/* Changes the inverted look setting in the profile of the first local player, for the scripts. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>

struct s_player_profile;
struct s_player_profile_controller_view
{
	byte field_0[0x24];
	long controller_index;
	byte field_28[0x21c - 0x28];
};

struct __declspec(align(8)) s_player_profile_look_settings
{
	byte field_0[0xfc];
	dword controller_flags;
	byte field_100[0x1e0 - 0x100];
};

struct s_player_slot_profile_view
{
	dword flags;
	byte field_4[0x18 - 4];
	byte profile[0x1e0];
	long profile_index;
	byte field_1fc[0xc70 - 0x1fc];
};

void __stdcall player_slot_change_profile(long index, s_player_profile *profile, long profile_index);
void main_request_profile_save(void);

#pragma inline_depth(0)
// Turns inverted look on or off in the profile of the first local player and asks for the profile to be
// saved. The slot's profile is used only if the slot is signed in; otherwise the settings start out as zeros.
// Reading the argument's address is there to match the original's code.
// @retail 0x187df0 standard
void __stdcall player_profile_set_invert_look(bool is_inverted)
{
	(void)&is_inverted;
	__declspec(align(8)) s_player_profile_look_settings settings;
	long user_index = NONE;
	for (long i = 0; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			user_index = i;
			break;
		}
	}
	if (user_index != NONE)
	{
		long player_index = g_local_player_assignments->entries[user_index];
		long slot_index = ((s_player_profile_controller_view *)g_player_records->data)[player_index & 0xffff].controller_index;
		if (slot_index != NONE)
		{
			s_player_slot_profile_view *slot = (s_player_slot_profile_view *)g_player_slots + slot_index;
			long saved_profile_index;
			if (slot && (slot->flags & 0x10))
			{
				memcpy(&settings, slot->profile, 0x1e0);
				saved_profile_index = slot->profile_index;
			}
			else
			{
				memset(&settings, 0, 0x1e0);
				saved_profile_index = NONE;
			}
			if (is_inverted)
				settings.controller_flags |= 1;
			else
				settings.controller_flags &= ~1;
			player_slot_change_profile(slot_index, (s_player_profile *)&settings, saved_profile_index);
			main_request_profile_save();
		}
	}
}
#pragma inline_depth(255)

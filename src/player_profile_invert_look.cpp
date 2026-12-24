// @flags /O2 /arch:SSE /Gr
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

void __stdcall player_slot_change_profile(long arg_0, s_player_profile *arg_1, long arg_2);
void main_request_profile_save(void);

#pragma inline_depth(0)
// Retail takes its argument on the stack and returns with ret 4, though
// nothing takes this function's address.
// @retail 0x187df0 standard
void __stdcall player_profile_set_invert_look(bool arg_0)
{
	(void)&arg_0;
	__declspec(align(8)) s_player_profile_look_settings local_0;
	long local_1 = NONE;
	for (long local_2 = 0; local_2 < 4; local_2++)
	{
		if (g_local_player_assignments->entries[local_2] != NONE)
		{
			local_1 = local_2;
			break;
		}
	}
	if (local_1 != NONE)
	{
		long local_3 = g_local_player_assignments->entries[local_1];
		long local_4 = ((s_player_profile_controller_view *)g_player_records->data)[local_3 & 0xffff].controller_index;
		if (local_4 != NONE)
		{
			s_player_slot_profile_view *local_5 = (s_player_slot_profile_view *)g_player_slots + local_4;
			long local_6;
			if (local_5 && (local_5->flags & 0x10))
			{
				memcpy(&local_0, local_5->profile, 0x1e0);
				local_6 = local_5->profile_index;
			}
			else
			{
				memset(&local_0, 0, 0x1e0);
				local_6 = NONE;
			}
			if (arg_0)
				local_0.controller_flags |= 1;
			else
				local_0.controller_flags &= ~1;
			player_slot_change_profile(local_4, (s_player_profile *)&local_0, local_6);
			main_request_profile_save();
		}
	}
}
#pragma inline_depth(255)

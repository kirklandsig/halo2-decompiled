// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"

struct s_campaign_start_options_view
{
	long start_kind;
	byte field_4[0x18 - 4];
	long map_id;
	byte field_1c[0x12c - 0x1c];
	bool is_cooperative;
};

struct s_campaign_player_slot_view
{
	dword flags;
	byte field_4[0x1f8 - 4];
	long profile_index;
	byte field_1fc[0xc70 - 0x1fc];
};

#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern bool g_campaign_resume_requested;
#endif
void player_slots_set_campaign_level(long arg_0);
long player_slot_get_single_profile(void);
void game_state_load_from_profile(long arg_0);

// Records the campaign level in player profiles and attempts a requested solo save restore.
// @retail 0x18f0a0
void __stdcall campaign_on_map_started(s_campaign_start_options_view const *arg_0)
{
	s_campaign_start_options_view const *const *local_3 = &arg_0;
	arg_0 = *local_3;
	if (arg_0->start_kind == 1 && arg_0->map_id != NONE)
		player_slots_set_campaign_level(arg_0->map_id);
	if (!arg_0->is_cooperative && g_campaign_resume_requested)
	{
		long local_0 = NONE;
		long local_1 = player_slot_get_single_profile();
		if (local_1 != NONE)
		{
			s_campaign_player_slot_view *local_2 = (s_campaign_player_slot_view *)g_player_slots + local_1;
			if (local_2->flags & 0x10)
				local_0 = local_2->profile_index;
		}
		game_state_load_from_profile(local_0);
	}
}

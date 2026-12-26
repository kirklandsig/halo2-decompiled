// @flags /O2 /arch:SSE /Gr
/* What happens once a campaign map has started: the level is noted in the players' profiles, and a saved
   campaign is resumed if the player asked for it. */
#include "base_definitions.h"
#include "window_channels.h"
#include "globals.h"
#include "campaign_startup.h"
#include "game_option_records.h"
#include "game_loop.h"
#include "player_slot_state.h"
#include "game_state_memory.h"
#include "record_pool.h"

struct s_campaign_player_slot_view
{
	dword flags;
	byte field_4[0x1f8 - 4];
	long profile_index;
	byte field_1fc[0xc70 - 0x1fc];
};


long player_slot_get_single_profile(void);

// In the campaign, records a non-NONE map in preferences and indexed profiles. A resume request
// outside cooperative play tries to load the sole signed-in player's save. The loader receives
// NONE if there is no single signed-in slot.
// @retail 0x18f0a0
void __stdcall campaign_on_map_started(s_game_options const *options)
{
	/* Read through a pointer to match the original's code. */
	s_game_options const *const *options_reference = &options;
	options = *options_reference;
	if (options->game_type == _game_state_campaign && options->map_id != NONE)
		player_slots_set_campaign_level(options->map_id);
	if (!options->is_cooperative && g_window_manager.is_campaign_resume_requested)
	{
		long saved_profile_index = NONE;
		long slot_index = player_slot_get_single_profile();
		if (slot_index != NONE)
		{
			s_campaign_player_slot_view *slot = (s_campaign_player_slot_view *)g_player_slots + slot_index;
			if (slot->flags & 0x10) /* signed in */
				saved_profile_index = slot->profile_index;
		}
		game_state_load_from_profile(saved_profile_index);
	}
}

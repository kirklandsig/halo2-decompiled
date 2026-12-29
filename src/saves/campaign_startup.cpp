// @flags /O2 /arch:SSE /Gr
/* What happens once a campaign map has started: the level is noted in the preferences and the players' profiles.
   Then, outside cooperative play, the game tries to load the saved campaign if the player asked to resume it. */
#include "base_definitions.h"
#include "window_channels.h"
#include "globals.h"
#include "campaign_startup.h"
#include "game_option_records.h"
#include "game_loop.h"
#include "player_slot_state.h"
#include "player_slots.h"
#include "game_state_memory.h"
#include "record_pool.h"

long player_slot_get_single_signed_in_slot(void);

// Records the campaign level and handles a request to resume a saved game.
// A campaign map with an ID other than NONE goes into preferences and stored profiles.
// Outside cooperative play, a resume request tries to load the sole signed-in player's save.
// Without exactly one signed-in player who has a stored profile, the loader receives NONE and loads nothing.
// @retail 0x18f0a0
void __stdcall campaign_on_map_started(s_game_options const *options)
{
	/* Read through a pointer to match the original's code. */
	s_game_options const *const *options_reference = &options;
	options = *options_reference;
	if (options->game_mode == _game_mode_campaign_level && options->map_id != NONE)
		player_slots_set_campaign_level(options->map_id);
	if (!options->is_cooperative && g_window_manager.is_campaign_resume_requested)
	{
		long saved_profile_index = NONE;
		long slot_index = player_slot_get_single_signed_in_slot();
		if (slot_index != NONE)
		{
			// The profile view supplies the file index. Casting the array before indexing matches the original code.
			s_player_slot_view *slot = &((s_player_slot_view *)g_player_slots)[slot_index];
			if (slot->flags & _player_slot_flag_signed_in)
				saved_profile_index = slot->profile_index;
		}
		game_state_load_from_profile(saved_profile_index);
	}
}

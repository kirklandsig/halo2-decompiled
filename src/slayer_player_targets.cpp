// @flags /O2 /arch:SSE /Gr
/* The Slayer game engine: its object, the start of a map, the opening announcement, and the target that each
   player record keeps. Nothing in the source picks a target. on_player_joined sets it to NONE,
   on_player_index_changed moves it to a new slot, and no other code names the field.
   Kills are scored in game_engine_defaults.cpp and teammates are marked in
   game_engine_teammate_markers.cpp. multiplayer_mode_classes.h declares the methods. */

#include "game_loop.h"
#include "player_datum.h"
#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_events.h"

enum
{
	_slayer_opening_announcement = 0
};

// Slayer clears s_game_type_state_prefix::values[0] through values[3] in the match state.
// With four separate fields the port compiler clears them together. Array access splits the store.
struct s_slayer_state
{
	// Slayer never reads these four words after map setup.
	long unknown00;
	long unknown04;
	long unknown08;
	long unknown0c;
};

s_slayer_state *g_slayer_game_state;

c_kill_scoring_engine g_kill_scoring_engine_object;
/* At startup, globals.cpp copies this pointer into g_game_engine_table. */
c_game_engine *g_kill_scoring_mode_engine = &g_kill_scoring_engine_object;

// Clears the Slayer state for the new map and always returns true.
// @retail 0x2bbf50
bool c_kill_scoring_engine::initialize_for_map()
{
	s_slayer_state *state = (s_slayer_state *)&g_multiplayer_match_state->game_type_state;

	state->unknown00 = 0;
	state->unknown04 = 0;
	state->unknown08 = 0;
	g_slayer_game_state = state;
	state->unknown0c = 0;
	return true;
}

// Clears the joining player's target.
// @retail 0x2bbf70
void c_kill_scoring_engine::on_player_joined(long player_index)
{
	PLAYER_DATUM_AT(player_index)->slayer_target_player_index = NONE;
}

// Sends the opening announcement to the player who just became ready. In a distributed game the host
// also sends the announcement to the clients for dispatch. Distributed clients do nothing here.
// @retail 0x2bbfa0
void c_kill_scoring_engine::on_player_ready(long player_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_event event;

		event.type = _game_event_group_slayer;
		event.subtype = _slayer_opening_announcement;
		event.cause_player_index = NONE;
		event.cause_team = NONE;
		event.effect_player_index = NONE;
		event.effect_team = NONE;
		event.display_count = 0;
		event.territory_index = NONE;
		event.recipient_player_index = player_index;
		simulation_event_send_game_engine(&event);
		game_engine_event_dispatch(&event);
	}
}

// Updates every player targeting the old slot to follow the target to its new slot.
// @retail 0x2bc110
void c_kill_scoring_engine::on_player_index_changed(long old_player_index, long new_player_index)
{
	s_record_pool_iterator iterator;

	iterator.data = g_player_records;
	iterator.datum_index = NONE;
	iterator.index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		s_player_datum *player = PLAYER_DATUM_AT(iterator.datum_index);

		if (player->slayer_target_player_index == old_player_index)
			player->slayer_target_player_index = new_player_index;
	}
}

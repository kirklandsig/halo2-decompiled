// @flags /O2 /arch:SSE /Gr
/* Keeps what the HUD shows about players in a match: the marker over a player's head, which reports an activity such
   as firing or a hit for half a second, the marker at the place where a player died, and the name of the player
   that somebody aims at, which fades in and out.
   player_marker_set_activity starts an activity or queues it. The other two functions run for each player once a
   tick (multiplayer_match_transitions.cpp). player_hud_markers.cpp builds the markers.
   hud_marker_draw in hud_marker_projection.cpp draws them. */

#include "base_definitions.h"
#include "player_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "player_marker_activity.h"
#include "player_hud_markers.h"
#include "player_update_fields.h"
#include "simulation_entity_create.h"
#include "player_control_view.h"
#include "game_engine_shared_rules.h"
#include "game_loop.h"

// The initial duration of an activity. A repeat can restart the timer. A third activity can cut it short.
#define k_marker_activity_seconds 0.5f

// The opacity of a name that shows in full, as a real. k_full_name_opacity is the same number.
#define k_name_fade_full 256.0f
// How long a name takes to appear, and to make room for the name of another player.
#define k_name_switch_seconds 0.25f

// Returns the player record for this handle.
static inline s_player_datum *game_engine_player_get(long player_index)
{
	return (s_player_datum *)(g_player_records->data + (player_index & k_player_slot_mask) * sizeof(s_player_datum));
}

// Counts down the player's death marker by one tick on every machine. A distributed client gets the activity
// from the host. Other machines count down the activity and let the queued one take over when it expires.
// @retail 0x162a30
void player_marker_update(long player_index)
{
	long player_slot = player_index & k_player_slot_mask;
	// This record reads the death timers and the current activity as signed values. The network uses unsigned fields.
	s_player_marker_state *marker_state = (s_player_marker_state *)&g_multiplayer_match_state->players[player_slot];

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		long previous = marker_state->marker_activity;

		if (marker_state->activity_ticks_remaining != 0 && --marker_state->activity_ticks_remaining == 0)
		{
			if (marker_state->queued_activity != k_no_marker_activity)
			{
				marker_state->marker_activity = marker_state->queued_activity;
				marker_state->activity_ticks_remaining = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_marker_activity_seconds);
				marker_state->queued_activity = k_no_marker_activity;
			}
			else
			{
				marker_state->marker_activity = k_no_marker_activity;
				marker_state->activity_ticks_remaining = 0;
			}
		}
		if (previous != marker_state->marker_activity && game_engine_get())
		{
			long player_entity_index = g_multiplayer_match_state->player_entity_indices[(short)player_slot];

			if (player_entity_index != NONE)
			{
				simulation_entity_mark_changed(player_entity_index, k_player_update_marker_activity_flag);
			}
		}
	}
	if (marker_state->death_marker_duration_ticks != 0)
	{
		long time = marker_state->death_marker_remaining_ticks - 1;

		time = time > 0 ? time : 0;
		marker_state->death_marker_remaining_ticks = (short)time;
		if ((short)time == 0)
		{
			marker_state->has_death_marker = false;
			marker_state->death_marker_duration_ticks = 0;
			marker_state->death_marker_remaining_ticks = 0;
		}
	}
}

// Fades the name of the player whom a local player aims at. It appears in a quarter of a second. It goes in a
// second if the player aims at nobody, or in a quarter of a second for the name of another player, which
// follows once the old name is gone.
// @retail 0x161f30
void player_name_update_target_fade(long player_index)
{
	s_player_datum *player = game_engine_player_get(player_index);
	long target_index = NONE;
	long fast_step = real_to_long(k_name_fade_full / (g_game_time_globals->ticks_per_second * k_name_switch_seconds));
	long slow_step = real_to_long(k_name_fade_full / g_game_time_globals->ticks_per_second);
	if (player->user_index != NONE)
	{
		target_index = player_control_find_aimed_player(player->user_index);
	}
	if (player->name_target_index != target_index)
	{
		if (player->name_opacity > 0 && target_index == NONE)
		{
			player->name_opacity = player->name_opacity - slow_step > 0 ? player->name_opacity - slow_step : 0;
		}
		else if (player->name_opacity > 0 && target_index != NONE)
		{
			player->name_opacity = player->name_opacity - fast_step > 0 ? player->name_opacity - fast_step : 0;
		}
		if (player->name_opacity == 0)
		{
			player->name_target_index = target_index;
		}
	}
	else
	{
		long opacity = player->name_opacity;

		if (opacity + fast_step > k_full_name_opacity)
		{
			opacity = k_full_name_opacity;
		}
		else
		{
			opacity += fast_step;
		}
		player->name_opacity = (short)opacity;
	}
}

// Shows an activity on a player's marker for half a second or queues it behind the current one. Does nothing on
// distributed clients.
// If a third distinct activity comes, the queued one is shown at once, unless a hit is showing, and the third one is
// queued in its place.
// Repeating the current activity refreshes its timer unless a hit is waiting behind it.
// @retail 0x1628f0
void player_marker_set_activity(long player_index, char activity)
{
	long player_slot = player_index & k_player_slot_mask;
	s_player_marker_state *marker_state = (s_player_marker_state *)&g_multiplayer_match_state->players[player_slot];

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		long previous = marker_state->marker_activity;

		// Clearing the marker also cancels the waiting activity.
		if (activity == k_no_marker_activity)
		{
			marker_state->marker_activity = k_no_marker_activity;
			marker_state->activity_ticks_remaining = 0;
			marker_state->queued_activity = k_no_marker_activity;
		}
		else if (marker_state->marker_activity == k_no_marker_activity)
		{
			marker_state->marker_activity = activity;
			marker_state->activity_ticks_remaining = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_marker_activity_seconds);
		}
		else if (activity != marker_state->marker_activity)
		{
			if (activity != marker_state->queued_activity)
			{
				if (marker_state->queued_activity == k_no_marker_activity)
				{
					marker_state->queued_activity = activity;
				}
				else
				{
					// A third activity advances the queue unless a hit is showing.
					if (marker_state->marker_activity != k_marker_activity_damaged)
					{
						marker_state->marker_activity = marker_state->queued_activity;
						marker_state->activity_ticks_remaining = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_marker_activity_seconds);
					}
					marker_state->queued_activity = activity;
				}
			}
		}
		// Repeats extend the display unless a hit is waiting.
		else if (activity == k_marker_activity_damaged || marker_state->queued_activity != k_marker_activity_damaged)
		{
			marker_state->activity_ticks_remaining = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_marker_activity_seconds);
		}
		// Clients need an update only when the visible activity changes.
		if (previous != marker_state->marker_activity && game_engine_get())
		{
			long player_entity_index = g_multiplayer_match_state->player_entity_indices[(short)player_slot];

			if (player_entity_index != NONE)
			{
				simulation_entity_mark_changed(player_entity_index, k_player_update_marker_activity_flag);
			}
		}
	}
}

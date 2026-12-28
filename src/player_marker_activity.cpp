// @flags /O2 /arch:SSE /Gr
/* What the marker over a player's head shows for a moment (an activity such as damage), and the name of the
   player that somebody looks at, which fades in and out. */

#include "base_definitions.h"
#include "player_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "player_marker_activity.h"
#include "player_update_fields.h"
#include "simulation_entity_create.h"
#include "player_control_view.h"
#include "game_engine_shared_rules.h"
#include "game_loop.h"

enum
{
	k_no_marker_activity = 0
};

#define k_marker_activity_seconds 0.5f

#define k_name_fade_full 256.0f
#define k_name_switch_seconds 0.25f

// Returns the player record for this handle.
static inline s_player_datum *game_engine_player_get(long player_index)
{
	return (s_player_datum *)(g_player_records->data + (player_index & k_player_slot_mask) * sizeof(s_player_datum));
}

// Updates the activity and death marker shown for a player. All machines count down the death marker.
// Distributed clients receive the activity from the host. Elsewhere, the queued activity takes over
// when the current one expires.
// @retail 0x162a30
void player_marker_update(long player_index)
{
	long index = player_index & k_player_slot_mask;
	// The marker view reads the death timers and current action as signed values. The network uses unsigned fields.
	s_game_engine_player_info *info = (s_game_engine_player_info *)&g_multiplayer_match_state->players[index];

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		long previous = info->waypoint_action;

		if (info->activity_ticks_remaining != 0 && --info->activity_ticks_remaining == 0)
		{
			if (info->queued_activity != k_no_marker_activity)
			{
				info->waypoint_action = info->queued_activity;
				info->activity_ticks_remaining = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_marker_activity_seconds);
				info->queued_activity = k_no_marker_activity;
			}
			else
			{
				info->waypoint_action = k_no_marker_activity;
				info->activity_ticks_remaining = 0;
			}
		}
		if (previous != info->waypoint_action && game_engine_get())
		{
			long slot = g_multiplayer_match_state->slots[(short)index];

			if (slot != NONE)
			{
				simulation_entity_mark_changed(slot, k_player_update_waypoint_action_flag);
			}
		}
	}
	if (info->death_marker_duration_ticks != 0)
	{
		long time = info->death_marker_remaining_ticks - 1;

		time = time > 0 ? time : 0;
		info->death_marker_remaining_ticks = (short)time;
		if ((short)time == 0)
		{
			info->has_death_marker = false;
			info->death_marker_duration_ticks = 0;
			info->death_marker_remaining_ticks = 0;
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

// Sets the activity shown on a player's marker or queues it behind the current one, except on distributed clients.
// If a third distinct activity comes, the queued one is shown at once, unless a hit is showing, and the third one is
// queued in its place.
// Repeating the current activity refreshes its timer unless a hit is waiting behind it.
// @retail 0x1628f0
void player_marker_set_activity(long player_index, char state)
{
	long index = player_index & k_player_slot_mask;
	s_game_engine_player_info *info = (s_game_engine_player_info *)&g_multiplayer_match_state->players[index];

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		long previous = info->waypoint_action;

		// Clearing the marker also cancels the waiting activity.
		if (state == k_no_marker_activity)
		{
			info->waypoint_action = k_no_marker_activity;
			info->activity_ticks_remaining = 0;
			info->queued_activity = k_no_marker_activity;
		}
		else if (info->waypoint_action == k_no_marker_activity)
		{
			info->waypoint_action = state;
			info->activity_ticks_remaining = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_marker_activity_seconds);
		}
		else if (state != info->waypoint_action)
		{
			if (state != info->queued_activity)
			{
				if (info->queued_activity == k_no_marker_activity)
				{
					info->queued_activity = state;
				}
				else
				{
					// A third activity advances the queue unless a hit is showing.
					if (info->waypoint_action != k_marker_activity_damaged)
					{
						info->waypoint_action = info->queued_activity;
						info->activity_ticks_remaining = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_marker_activity_seconds);
					}
					info->queued_activity = state;
				}
			}
		}
		// Repeats extend the display unless a hit is waiting.
		else if (state == k_marker_activity_damaged || info->queued_activity != k_marker_activity_damaged)
		{
			info->activity_ticks_remaining = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_marker_activity_seconds);
		}
		// Clients need an update only when the visible activity changes.
		if (previous != info->waypoint_action && game_engine_get())
		{
			long slot = g_multiplayer_match_state->slots[(short)index];

			if (slot != NONE)
			{
				simulation_entity_mark_changed(slot, k_player_update_waypoint_action_flag);
			}
		}
	}
}

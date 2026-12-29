// @flags /O2 /arch:SSE /Gr
/* Marks local players who betray teammates too often and limits how often they may ask to boot a
   betrayer, that is to remove that player from the game. Start at player_betrayal_record_kill for
   the first and player_can_boot_betrayer for the second. player_betrayal_limits_update makes both
   counts fall with time.
   Local players share a betrayal score and a boot count in the saved preferences. A teammate kill
   adds one to the whole part of the score. An assist restarts the timer but adds no points at the
   default weight. Both mark the player's slot if the score reaches the limit. Each controller has
   a slot in g_player_slots. The mark goes out with the player's session properties. Only a marked
   betrayer gives the victim a prompt to boot (player_betrayal_prompt.cpp). Too many boot
   requests take away the right to boot. The network configuration sets the limits and decay
   times. The casts to s_player_slot_view reach the mark, betrayal_limit_reached, which
   s_player_slot in globals.h does not name. */

#include "base_definitions.h"
#include "network_configuration_records.h"
#include "globals.h"
#include "saved_preferences.h"
#include <xtl.h>
#include <string.h>
#include "player_datum.h"
#include "player_slots.h"
#include "player_slot_state.h"
#include "player_lifecycle.h"
#include "local_player_lookup.h"

/* When the score and the boot count last changed, so that each falls after a time of its own, and when both were
   last checked. The times are in milliseconds. An assist restarts score_time even if the score stays the same. */
struct s_player_betrayal_timers
{
	dword score_time;
	dword count_time;
	long unused_after_initialization;
	dword update_time;
};

s_player_betrayal_timers g_player_betrayal_timers;

// Returns the shared timers for a player with a controller on this console, NULL for anyone else. Only such
// players change the counters.
PRIVATE inline s_player_betrayal_timers *player_betrayal_get_timers(long player_index)
{
	s_player_betrayal_timers *result = NULL;

	if (player_index != NONE)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);

		// The controller index is read through a volatile pointer to match the original's code.
		if (((volatile s_player_datum *)player)->controller_index != NONE)
			result = &g_player_betrayal_timers;
	}
	return result;
}

// Resets the timers. The saved score and count stay.
// @retail 0x225700
void player_betrayal_timers_initialize(void)
{
	memset(&g_player_betrayal_timers, 0, sizeof(g_player_betrayal_timers));
	g_player_betrayal_timers.unused_after_initialization = NONE;
}

// Lowers the shared betrayal score and boot count as their respective timers expire.
// Checks both timers once, using the first active local player with a controller.
// If the score falls below the threshold, clears only that controller's betrayal flag.
// @retail 0x225730
void player_betrayal_limits_update(void)
{
	dword now_ms = GetTickCount();

	for (long local_player = first_user_with_a_player(); local_player != NONE;
		local_player = local_player_next_inline(local_player))
	{
		long player_index = player_get_index(local_player);
		s_player_datum *player = PLAYER_DATUM_AT(player_index);

		if (player_betrayal_get_timers(player_index))
		{
			bool preferences_changed = true;

			if (global_preferences_globals.current.betrayal_score > 0.0f
				&& now_ms - g_player_betrayal_timers.score_time > g_network_configuration.betrayal_decay_time)
			{
				real score = global_preferences_globals.current.betrayal_score - 1.0f;

				if (!(score > 0.0f))
					score = 0.0f;
				g_player_betrayal_timers.score_time = now_ms;
				global_preferences_globals.current.betrayal_score = score;
				global_preferences_globals.dirty = preferences_changed;
				if (g_network_configuration.betrayal_score_threshold > score)
				{
					((s_player_slot_view *)g_player_slots)[player->controller_index].betrayal_limit_reached = false;
					player_slot_send_session_record(player->controller_index);
				}
			}
			if (global_preferences_globals.current.betrayal_boot_count > 0
				&& now_ms - g_player_betrayal_timers.count_time > g_network_configuration.boot_count_decay_time)
			{
				long count = global_preferences_globals.current.betrayal_boot_count - 1;

				g_player_betrayal_timers.count_time = now_ms;
				global_preferences_globals.dirty = preferences_changed;
				global_preferences_globals.current.betrayal_boot_count = count > 0 ? count : 0;
			}
			g_player_betrayal_timers.update_time = now_ms;
			return;
		}
	}
}

// Adds one to the whole part of the betrayal score when a local player kills a teammate.
// Marks the player's slot if the resulting score reaches the threshold.
// @retail 0x225880
void player_betrayal_record_kill(
	long player_index)
{
	s_player_betrayal_timers *timers = player_betrayal_get_timers(player_index);

	if (timers)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);
		long score;

		timers->score_time = GetTickCount();
		score = (long)((long)global_preferences_globals.current.betrayal_score + 1.0f);
		if ((real)score >= g_network_configuration.betrayal_score_threshold)
		{
			((s_player_slot_view *)g_player_slots)[player->controller_index].betrayal_limit_reached = true;
			player_slot_send_session_record(player->controller_index);
		}
		global_preferences_globals.current.betrayal_score = (real)score;
		global_preferences_globals.dirty = true;
	}
}

// Adds the assist weight to the betrayal score when a local player has helped to kill a teammate, and marks the
// player's slot when the score reaches the threshold. The score loses its fraction before and after the
// addition. So the default weight of 0.5 adds no points, but the assist still restarts the decay timer
// and checks the threshold.
// @retail 0x225910
void player_betrayal_record_assist(
	long player_index)
{
	s_player_betrayal_timers *timers = player_betrayal_get_timers(player_index);

	if (timers)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);
		long score;

		timers->score_time = GetTickCount();
		score = (long)((long)global_preferences_globals.current.betrayal_score + g_network_configuration.betrayal_assist_weight);
		if ((real)score >= g_network_configuration.betrayal_score_threshold)
		{
			((s_player_slot_view *)g_player_slots)[player->controller_index].betrayal_limit_reached = true;
			player_slot_send_session_record(player->controller_index);
		}
		global_preferences_globals.current.betrayal_score = (real)score;
		global_preferences_globals.dirty = true;
	}
}

// Counts a boot that a local player asks for and restarts the time until the boot count falls.
// @retail 0x2259a0
void player_betrayal_record_boot(
	long player_index)
{
	s_player_betrayal_timers *timers = player_betrayal_get_timers(player_index);

	if (timers)
	{
		long count = global_preferences_globals.current.betrayal_boot_count;

		timers->count_time = GetTickCount();
		global_preferences_globals.current.betrayal_boot_count = count + 1;
		global_preferences_globals.dirty = true;
	}
}

// Tells whether a player may ask to boot a betrayer: a local player with a controller, if the console's players
// have not asked too often. By default two earlier requests are allowed. The count includes requests whose
// outcome is still unknown.
__declspec(noinline)
// @retail 0x2259f0
bool player_can_boot_betrayer(
	long player_index)
{
	s_player_betrayal_timers *timers = player_betrayal_get_timers(player_index);
	bool result = false;

	if (timers && global_preferences_globals.current.betrayal_boot_count <= g_network_configuration.maximum_prior_boot_count)
		result = true;
	return result;
}

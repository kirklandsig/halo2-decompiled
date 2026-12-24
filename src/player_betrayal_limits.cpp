// @flags /O2 /arch:SSE /Gr
/* PLAYER_BETRAYAL_LIMITS.CPP: two decaying per-console levels raised by the players
   (global_preferences_globals.current.decaying_level, a real level, and global_preferences_globals.current.decaying_count, a count), lowered over time, and
   the times of their last changes (g_player_betrayal_timers); a lifecycle callback (entry
   15, initialize) resets the times */

#include "base_definitions.h"
#include "network_configuration_records.h"
#include "globals.h"
#include "saved_preferences.h"
#include <xtl.h>
#include <string.h>

struct s_player_betrayal_timers
{
	dword level_time;
	dword count_time;
	long unknown8;
	dword update_time;
};

/* a player (g_player_records) as seen here: its gamepad */
struct s_player_gamepad_view
{
	byte unknown00[0x24];
	long gamepad_index;
};

/* the player slots (g_player_slots) as seen here */
struct s_player_betrayal_slot
{
	byte unknown000[0x46c];
	bool level_reached;
	byte unknown46d[0xc70 - 0x46d];
};

s_player_betrayal_timers g_player_betrayal_timers;

/* the tuning values */

void player_slot_send_session_record(long gamepad_index);

PRIVATE inline s_player_gamepad_view *player_betrayal_get_player(long player_index)
{
	return (s_player_gamepad_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
}

PRIVATE inline s_player_betrayal_timers *player_betrayal_get_timers(long player_index)
{
	s_player_betrayal_timers *result = NULL;

	if (player_index != NONE)
	{
		s_player_gamepad_view *player = player_betrayal_get_player(player_index);

		if (((volatile s_player_gamepad_view *)player)->gamepad_index != NONE)
			result = &g_player_betrayal_timers;
	}
	return result;
}

// Resets the timers used to lower the betrayal score and boot count.
// @retail 0x225700
void player_betrayal_timers_initialize(void)
{
	memset(&g_player_betrayal_timers, 0, sizeof(g_player_betrayal_timers));
	g_player_betrayal_timers.unknown8 = NONE;
}

long players_first_active_local_player(void);
long player_get_index(long local_player_index);

/* lowers both levels once their intervals have passed, for the first active
   local player with a gamepad */
// @retail 0x225730
void player_betrayal_limits_update(void)
{
	dword time = GetTickCount();

	for (long local_player = players_first_active_local_player(); local_player != NONE; local_player = local_player_next_inline(local_player))
	{
		long player_index = player_get_index(local_player);
		s_player_gamepad_view *player = player_betrayal_get_player(player_index);

		if (player_betrayal_get_timers(player_index))
		{
			bool changed = true;

			if (global_preferences_globals.current.decaying_level > 0.0f && time - g_player_betrayal_timers.level_time > g_network_configuration.betrayal_decay_time)
			{
				real level = global_preferences_globals.current.decaying_level - 1.0f;

				if (!(level > 0.0f))
					level = 0.0f;
				g_player_betrayal_timers.level_time = time;
				global_preferences_globals.current.decaying_level = level;
				global_preferences_globals.dirty = changed;
				if (g_network_configuration.betrayal_score_threshold > level)
				{
					((s_player_betrayal_slot *)g_player_slots)[player->gamepad_index].level_reached = false;
					player_slot_send_session_record(player->gamepad_index);
				}
			}
			if (global_preferences_globals.current.decaying_count > 0 && time - g_player_betrayal_timers.count_time > g_network_configuration.boot_count_decay_time)
			{
				long count = global_preferences_globals.current.decaying_count - 1;

				g_player_betrayal_timers.count_time = time;
				global_preferences_globals.dirty = changed;
				global_preferences_globals.current.decaying_count = count > 0 ? count : 0;
			}
			g_player_betrayal_timers.update_time = time;
			return;
		}
	}
}

// Adds one to the local betrayal score and flags the player slot if the threshold is reached.
// @retail 0x225880
void player_betrayal_record_kill(
	long player_index)
{
	s_player_betrayal_timers *state = player_betrayal_get_timers(player_index);

	if (state)
	{
		s_player_gamepad_view *player = player_betrayal_get_player(player_index);
		long level;

		state->level_time = GetTickCount();
		level = (long)((long)global_preferences_globals.current.decaying_level + 1.0f);
		if ((real)level >= g_network_configuration.betrayal_score_threshold)
		{
			((s_player_betrayal_slot *)g_player_slots)[player->gamepad_index].level_reached = true;
			player_slot_send_session_record(player->gamepad_index);
		}
		global_preferences_globals.current.decaying_level = (real)level;
		global_preferences_globals.dirty = true;
	}
}

// Applies the configured betrayal assist weight to the local score and checks the slot threshold.
// @retail 0x225910
void player_betrayal_record_assist(
	long player_index)
{
	s_player_betrayal_timers *state = player_betrayal_get_timers(player_index);

	if (state)
	{
		s_player_gamepad_view *player = player_betrayal_get_player(player_index);
		long level;

		state->level_time = GetTickCount();
		level = (long)((long)global_preferences_globals.current.decaying_level + g_network_configuration.betrayal_assist_weight);
		if ((real)level >= g_network_configuration.betrayal_score_threshold)
		{
			((s_player_betrayal_slot *)g_player_slots)[player->gamepad_index].level_reached = true;
			player_slot_send_session_record(player->gamepad_index);
		}
		global_preferences_globals.current.decaying_level = (real)level;
		global_preferences_globals.dirty = true;
	}
}

// Increments the console boot count and restarts its decay timer when a local player requests a boot.
// @retail 0x2259a0
void player_betrayal_record_boot(
	long player_index)
{
	s_player_betrayal_timers *state = player_betrayal_get_timers(player_index);

	if (state)
	{
		long count = global_preferences_globals.current.decaying_count;

		state->count_time = GetTickCount();
		global_preferences_globals.current.decaying_count = count + 1;
		global_preferences_globals.dirty = true;
	}
}

__declspec(noinline)
// Checks that the player has a gamepad and the console boot count is within the configured limit.
// @retail 0x2259f0
bool player_can_boot_betrayer(
	long player_index)
{
	s_player_betrayal_timers *state = player_betrayal_get_timers(player_index);
	bool result = false;

	if (state && global_preferences_globals.current.decaying_count <= g_network_configuration.maximum_prior_boot_count)
		result = true;
	return result;
}

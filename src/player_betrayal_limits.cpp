// @flags /O2 /arch:SSE /Gr
/* Two counts that this console keeps in its saved preferences and lowers over time: the betrayal score
   (decaying_level), raised when a local player kills a teammate or helps to, and the number of betrayers
   its players have booted (decaying_count). Too high a score marks the player's slot, and too many boots
   take away the right to boot. The limits and times come from the network configuration. */

#include "base_definitions.h"
#include "network_configuration_records.h"
#include "globals.h"
#include "saved_preferences.h"
#include <xtl.h>
#include <string.h>

/* When the score and the boot count last changed, and when both were last checked, in milliseconds. All
   players share it. */
struct s_player_betrayal_timers
{
	dword level_time;
	dword count_time;
	long unknown8;
	dword update_time;
};

/* the gamepad of a player in g_player_records, or NONE */
struct s_player_gamepad_view
{
	byte unknown00[0x24];
	long gamepad_index;
};

/* a slot of g_player_slots; level_reached is set while the betrayal score is at the threshold or above */
struct s_player_betrayal_slot
{
	byte unknown000[0x46c];
	bool level_reached;
	byte unknown46d[0xc70 - 0x46d];
};

s_player_betrayal_timers g_player_betrayal_timers;

void player_slot_send_session_record(long gamepad_index);

PRIVATE inline s_player_gamepad_view *player_betrayal_get_player(long player_index)
{
	return (s_player_gamepad_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
}

/* NULL for a player without a gamepad on this console. */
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

// @retail 0x225700
void player_betrayal_timers_initialize(void)
{
	memset(&g_player_betrayal_timers, 0, sizeof(g_player_betrayal_timers));
	g_player_betrayal_timers.unknown8 = NONE;
}

long players_first_active_local_player(void);
long player_get_index(long local_player_index);

/* Lowers the score and the boot count by one each when their time since the last change has passed (by
   default 10 minutes and an hour), and clears the slot's mark when the score falls below the threshold.
   This happens once a call, for the first active local player with a gamepad. */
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

// Adds one to the betrayal score when a local player has killed a teammate, and marks the player's slot
// when the score reaches the threshold.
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

// Adds the weight of a betrayal assist to the score and checks the threshold in the same way. The sum is
// cut to a whole number, so the default weight of 0.5 adds nothing and only restarts the time until the
// score falls.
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

// Counts a boot that a local player asks for and restarts the time until the boot count falls.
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

// Whether the player has a gamepad on this console and the console has not booted too many betrayers lately
// (by default, 2 earlier boots are still allowed).
__declspec(noinline)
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

// @flags /O2 /arch:SSE /Gr
/* PLAYER_BETRAYAL_LIMITS.CPP: two decaying per-console levels raised by the players
   (g_510a0c, a real level, and g_510a10, a count), lowered over time, and
   the times of their last changes (g_502124); a lifecycle callback (entry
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

/* a player (g_4e8c24) as seen here: its gamepad */
struct s_player_gamepad_view
{
	byte unknown00[0x24];
	long gamepad_index;
};

/* the player slots (g_54e8e0) as seen here */
struct s_player_betrayal_slot
{
	byte unknown000[0x46c];
	bool level_reached;
	byte unknown46d[0xc70 - 0x46d];
};

s_player_betrayal_timers g_502124;
#define g_510a0c (global_preferences_globals.current.decaying_level)
#define g_510a10 (global_preferences_globals.current.decaying_count)

/* the tuning values */
#define g_4cf74c (g_network_configuration.value170c)
#define g_4cf750 (g_network_configuration.value1710)
#define g_4cf754 (g_network_configuration.real1714)
#define g_4cf758 (g_network_configuration.value1718)
#define g_4cf75c (g_network_configuration.real171c)

void player_slot_send_session_record(long gamepad_index);

PRIVATE inline s_player_gamepad_view *player_betrayal_get_player(long player_index)
{
	return (s_player_gamepad_view *)(g_4e8c24->data + (player_index & 0xffff) * 0x21c);
}

PRIVATE inline s_player_betrayal_timers *player_betrayal_get_timers(long player_index)
{
	s_player_betrayal_timers *result = NULL;

	if (player_index != NONE)
	{
		s_player_gamepad_view *player = player_betrayal_get_player(player_index);

		if (((volatile s_player_gamepad_view *)player)->gamepad_index != NONE)
			result = &g_502124;
	}
	return result;
}

// Resets the timers used to lower the betrayal score and boot count.
// @retail 0x225700
void player_betrayal_timers_initialize(void)
{
	memset(&g_502124, 0, sizeof(g_502124));
	g_502124.unknown8 = NONE;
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

			if (g_510a0c > 0.0f && time - g_502124.level_time > g_4cf74c)
			{
				real level = g_510a0c - 1.0f;

				if (!(level > 0.0f))
					level = 0.0f;
				g_502124.level_time = time;
				g_510a0c = level;
				global_preferences_globals.dirty = changed;
				if (g_4cf754 > level)
				{
					((s_player_betrayal_slot *)g_54e8e0)[player->gamepad_index].level_reached = false;
					player_slot_send_session_record(player->gamepad_index);
				}
			}
			if (g_510a10 > 0 && time - g_502124.count_time > g_4cf750)
			{
				long count = g_510a10 - 1;

				g_502124.count_time = time;
				global_preferences_globals.dirty = changed;
				g_510a10 = count > 0 ? count : 0;
			}
			g_502124.update_time = time;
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
		level = (long)((long)g_510a0c + 1.0f);
		if ((real)level >= g_4cf754)
		{
			((s_player_betrayal_slot *)g_54e8e0)[player->gamepad_index].level_reached = true;
			player_slot_send_session_record(player->gamepad_index);
		}
		g_510a0c = (real)level;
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
		level = (long)((long)g_510a0c + g_4cf75c);
		if ((real)level >= g_4cf754)
		{
			((s_player_betrayal_slot *)g_54e8e0)[player->gamepad_index].level_reached = true;
			player_slot_send_session_record(player->gamepad_index);
		}
		g_510a0c = (real)level;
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
		long count = g_510a10;

		state->count_time = GetTickCount();
		g_510a10 = count + 1;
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

	if (state && g_510a10 <= g_4cf758)
		result = true;
	return result;
}

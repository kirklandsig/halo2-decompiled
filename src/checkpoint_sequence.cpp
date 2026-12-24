// @flags /O2 /Ob1 /arch:SSE /Gr
/* CHECKPOINT_SEQUENCE.CPP: the checkpoint sequence the scripts start (g_checkpoint_sequence_globals:
   when the game may save, retried for a while) and the lifecycle callbacks
   of entry 66 (g_checkpoint_last_save_time, the time of the last attempt) */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include "slot_handler.h"

long *g_checkpoint_last_save_time;

/* the state at g_cutscene_globals (cutscene_state.cpp) as seen here */
struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

struct s_checkpoint_cutscene_view
{
	byte unknown00[5];
	bool active;
};

/* g_local_player_assignments as seen here: a flag at +5 */
struct s_checkpoint_players_globals_view
{
	byte unknown00[5];
	bool any_player_dead;
};

/* the players (g_player_records) as seen here: the unit */
struct s_checkpoint_player_view
{
	byte unknown00[0x2c];
	long unit_index;
};

struct s_checkpoint_unit_view
{
	byte unknown000[0xec];
	real vitality;
	byte unknown0f0[0x106 - 0xf0];
	short body_stun_ticks;
};

/* the actors (g_actors) as seen here */
struct s_checkpoint_actor_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x888 - 0x1c];
};

/* whether the game is in a state that blocks a checkpoint: each fills in
   the object responsible */
bool __stdcall projectile_find_first(long *value);
bool __stdcall items_find_detonating(long *value);
bool effects_any_near_player(void);
bool __stdcall units_find_attacking_or_dying(long *value);
bool ai_has_checkpoint_threat(long *unit_index); /* lane C's, ai.cpp */
bool __stdcall players_find_ungrounded_unit(long *value);
bool __stdcall players_find_shield_depleted_unit(long *value);
bool __stdcall vehicle_find_moving_near_player(long *value);
bool __stdcall vehicle_find_wreck_pending_damage(long *value);
long ai_find_actor_threatening_player(bool unknown); /* lane C's, ai.cpp */
void main_request_checkpoint_save(void);

PRIVATE inline long game_seconds_to_ticks_round(real seconds)
{
	real ticks = g_game_time_globals->ticks_per_second * seconds;
	long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

long game_time_clock_tick_count(void);

PRIVATE inline bool checkpoint_cooldown_is_over(void)
{
	if (*g_checkpoint_last_save_time == NONE || game_time_clock_tick_count() > *g_checkpoint_last_save_time + game_seconds_to_ticks_round(10.0f))
		return true;
	return false;
}

// Allocates game state space for the tick of the last checkpoint request.
// @retail 0x225f80
void checkpoint_sequence_allocate(void)
{
	g_checkpoint_last_save_time = (long *)game_state_reserve_block("unknown", "unknown", sizeof(long));
}

// Clears the last save time and cancels any pending checkpoint at the start of a map.
// @retail 0x225fc0
void checkpoint_sequence_reset(void)
{
	*g_checkpoint_last_save_time = NONE;
	g_checkpoint_sequence_globals.stage = 0;
}

// Checks that no projectile, detonation, nearby effect, unit action or enemy threat blocks a checkpoint.
// @retail 0x225fe0
bool checkpoint_is_combat_clear(void)
{
	long value;

	if (projectile_find_first(&value) || items_find_detonating(&value) || effects_any_near_player() || units_find_attacking_or_dying(&value) ||
		ai_has_checkpoint_threat(&value))
	{
		return false;
	}
	return true;
}

// Reports whether a checkpoint was requested within the last ten game seconds.
// @retail 0x226270
bool checkpoint_cooldown_is_active(void)
{
	return !checkpoint_cooldown_is_over();
}

// Raises each player unit below full vitality to full before requesting a save.
// @retail 0x2262d0
void checkpoint_restore_player_vitality(void)
{
	s_record_pool_iterator iterator;
	s_checkpoint_player_view *player;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_checkpoint_player_view *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->unit_index != NONE)
		{
			s_checkpoint_unit_view *unit = unit_try_and_get(player->unit_index);

			if (unit && 1.0f > unit->vitality)
			{
				unit->vitality = 1.0f;
				unit->body_stun_ticks = 0;
			}
		}
	}
}

// Checks the save interval, threats, player and vehicle states and records a blocking object when available.
// @retail 0x226190
bool checkpoint_can_save(void)
{
	bool result = true;

	g_checkpoint_sequence_globals.blocking_object_index = NONE;
	if (checkpoint_cooldown_is_active())
	{
		result = false;
	}
	else
	{
		long actor_index = ai_find_actor_threatening_player(false);

		if (actor_index != NONE)
		{
			g_checkpoint_sequence_globals.blocking_object_index = ((s_checkpoint_actor_view *)g_actors->data)[actor_index & 0xffff].unit_index;
			result = false;
		}
		else if (projectile_find_first(&g_checkpoint_sequence_globals.blocking_object_index))
			result = false;
		else if (items_find_detonating(&g_checkpoint_sequence_globals.blocking_object_index))
			result = false;
		else if (effects_any_near_player())
			result = false;
		else if (units_find_attacking_or_dying(&g_checkpoint_sequence_globals.blocking_object_index))
			result = false;
		else if (players_find_ungrounded_unit(&g_checkpoint_sequence_globals.blocking_object_index))
			result = false;
		else if (players_find_shield_depleted_unit(&g_checkpoint_sequence_globals.blocking_object_index))
			result = false;
		else if (((s_checkpoint_players_globals_view *)g_local_player_assignments)->any_player_dead)
			result = false;
		else if (g_current_game_options->is_reverting)
			result = false;
		else if (vehicle_find_moving_near_player(&g_checkpoint_sequence_globals.blocking_object_index))
			result = false;
		else if (vehicle_find_wreck_pending_damage(&g_checkpoint_sequence_globals.blocking_object_index))
			result = false;
	}
	return result;
}

// Advances a pending checkpoint, saving on demand or after three safe checks and timing out limited retries.
// @retail 0x226050
void checkpoint_sequence_update(void)
{
	s_checkpoint_cutscene_view *state = (s_checkpoint_cutscene_view *)g_cutscene_globals;

	if (state && state->active)
	{
		if (g_checkpoint_sequence_globals.stage == 4)
		{
			if (g_current_game_options->is_reverting)
			{
				g_checkpoint_sequence_globals.stage = 0;
			}
			else
			{
				g_checkpoint_sequence_globals.stage = 0;
				main_request_checkpoint_save();
			}
		}
	}
	else if (g_checkpoint_sequence_globals.stage > 0)
	{
		bool save = false;
		s_game_time_globals *game_time = g_game_time_globals;

		if (g_checkpoint_sequence_globals.stage >= 3)
		{
			if (g_current_game_options->is_reverting)
			{
				g_checkpoint_sequence_globals.stage = 0;
			}
			else
			{
				save = true;
			}
		}
		else
		{
			if (g_checkpoint_sequence_globals.retry_delay_ticks > 0)
			{
				g_checkpoint_sequence_globals.retry_delay_ticks--;
			}
			else
			{
				if (checkpoint_can_save())
				{
					if (++g_checkpoint_sequence_globals.safe_check_count >= 3)
						save = true;
				}
				else
				{
					g_checkpoint_sequence_globals.safe_check_count = 0;
				}
				g_checkpoint_sequence_globals.retry_delay_ticks = real_to_long(game_time->ticks_per_second * 0.33f);
			}
		}

		if (save)
		{
			g_checkpoint_sequence_globals.stage = 0;
			checkpoint_restore_player_vitality();
			main_request_checkpoint_save();
			*g_checkpoint_last_save_time = g_game_time_globals->game_time;
			return;
		}
		if (g_checkpoint_sequence_globals.stage != 2 &&
			(real)(game_time->game_time - g_checkpoint_sequence_globals.start_time) * game_time->rate >= 8.0f)
		{
			g_checkpoint_sequence_globals.stage = 0;
		}
	}
}

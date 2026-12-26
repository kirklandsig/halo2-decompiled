// @flags /O2 /Ob1 /arch:SSE /Gr
/* Checkpoints: the sequence that waits for a safe moment and then asks for the game to be saved. Scripts
   start and cancel it through g_checkpoint_sequence_globals. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include "slot_handler.h"
#include "checkpoint_sequence.h"
#include "cutscene_state.h"
#include "items.h"
#include "effect_instances.h"
#include "unit_object_type.h"
#include "ai.h"
#include "player_lifecycle.h"
#include "vehicles.h"
#include "main_requests.h"
#include "game_time_and_random.h"

enum
{
	_checkpoint_stage_idle = 0,
	_checkpoint_stage_timed,
	_checkpoint_stage_wait_until_safe,
	_checkpoint_stage_forced,
	_checkpoint_stage_cutscene
};

enum
{
	k_checkpoint_required_safe_checks = 3
};

#define k_checkpoint_cooldown_seconds 10.0f
#define k_checkpoint_check_interval_seconds 0.33f
#define k_checkpoint_timeout_seconds 8.0f

/* the tick of the last checkpoint, or -1; it is part of the saved game state */
long *g_checkpoint_last_save_time;

/* the start of s_cutscene_globals (cutscene_state.cpp); active tells that a cutscene is playing */
struct s_cutscene_globals;

struct s_checkpoint_cutscene_view
{
	byte unknown00[5];
	bool active;
};

/* the start of what g_local_player_assignments points to */
struct s_checkpoint_players_globals_view
{
	byte unknown00[5];
	bool any_player_dead;
};

/* a player of g_player_records as read here */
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

/* an actor of g_actors as read here */
struct s_checkpoint_actor_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x888 - 0x1c];
};

/* Each tells whether something holds back a checkpoint; where it takes a pointer, it gives the object
   responsible. */
bool __stdcall projectile_find_first(long *projectile_index);
long ai_find_actor_threatening_player(bool is_respawn_check); /* ai.cpp; gives an actor, or -1 */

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

PRIVATE inline bool checkpoint_cooldown_is_over(void)
{
	if (*g_checkpoint_last_save_time == NONE || game_time_clock_tick_count() > *g_checkpoint_last_save_time + game_seconds_to_ticks_round(k_checkpoint_cooldown_seconds))
		return true;
	return false;
}

// Reserves space in the game state for the tick of the last checkpoint.
// @retail 0x225f80
void checkpoint_sequence_allocate(void)
{
	g_checkpoint_last_save_time = (long *)game_state_reserve_block("unknown", "unknown", sizeof(long));
}

// Forgets the last checkpoint and cancels a pending one at the start of a map.
// @retail 0x225fc0
void checkpoint_sequence_reset(void)
{
	*g_checkpoint_last_save_time = NONE;
	g_checkpoint_sequence_globals.stage = _checkpoint_stage_idle;
}

// Tells whether no projectile, detonation, effect near a player, unit action or enemy holds back a
// checkpoint.
// @retail 0x225fe0
bool checkpoint_is_combat_clear(void)
{
	long blocking_object_index;

	if (projectile_find_first(&blocking_object_index) || items_find_detonating(&blocking_object_index) || effects_any_near_player() || units_find_attacking_or_dying(&blocking_object_index) ||
		ai_has_checkpoint_threat(&blocking_object_index))
	{
		return false;
	}
	return true;
}

// Tells whether the last checkpoint was made within the last ten seconds of game time.
// @retail 0x226270
bool checkpoint_cooldown_is_active(void)
{
	return !checkpoint_cooldown_is_over();
}

// Gives each player unit below full vitality its full vitality back and ends its stun, before a save.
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

// Tests whether a checkpoint is safe. When a check identifies an object blocking the save,
// blocking_object_index records it. Checks such as the cooldown leave the index at NONE.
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
		else if (g_current_game->is_reverting)
			result = false;
		else if (vehicle_find_moving_near_player(&g_checkpoint_sequence_globals.blocking_object_index))
			result = false;
		else if (vehicle_find_wreck_pending_damage(&g_checkpoint_sequence_globals.blocking_object_index))
			result = false;
	}
	return result;
}

// Advances a pending checkpoint request. Timed and wait-until-safe requests need three consecutive
// safe checks; timed requests expire after eight seconds of game time. Forced and cutscene requests
// save at once unless reverting; only cutscene requests run during a cutscene.
// @retail 0x226050
void checkpoint_sequence_update(void)
{
	s_checkpoint_cutscene_view *state = (s_checkpoint_cutscene_view *)g_cutscene_globals;

	if (state && state->active)
	{
		/* A cutscene save skips both player healing and the update of the cooldown time. */
		if (g_checkpoint_sequence_globals.stage == _checkpoint_stage_cutscene)
		{
			if (g_current_game->is_reverting)
			{
				g_checkpoint_sequence_globals.stage = _checkpoint_stage_idle;
			}
			else
			{
				g_checkpoint_sequence_globals.stage = _checkpoint_stage_idle;
				main_request_checkpoint_save();
			}
		}
	}
	else if (g_checkpoint_sequence_globals.stage > _checkpoint_stage_idle)
	{
		bool save = false;
		s_game_time_globals *game_time = g_game_time_globals;

		if (g_checkpoint_sequence_globals.stage >= _checkpoint_stage_forced)
		{
			if (g_current_game->is_reverting)
			{
				g_checkpoint_sequence_globals.stage = _checkpoint_stage_idle;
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
					if (++g_checkpoint_sequence_globals.safe_check_count >= k_checkpoint_required_safe_checks)
						save = true;
				}
				else
				{
					g_checkpoint_sequence_globals.safe_check_count = 0;
				}
				/* Skip about a third of a second of ticks, then check on the following tick. */
				g_checkpoint_sequence_globals.retry_delay_ticks = real_to_long(game_time->ticks_per_second * k_checkpoint_check_interval_seconds);
			}
		}

		if (save)
		{
			g_checkpoint_sequence_globals.stage = _checkpoint_stage_idle;
			checkpoint_restore_player_vitality();
			main_request_checkpoint_save();
			*g_checkpoint_last_save_time = g_game_time_globals->game_time;
			return;
		}
		if (g_checkpoint_sequence_globals.stage != _checkpoint_stage_wait_until_safe &&
			(real)(game_time->game_time - g_checkpoint_sequence_globals.start_time) * game_time->seconds_per_tick >= k_checkpoint_timeout_seconds)
		{
			g_checkpoint_sequence_globals.stage = _checkpoint_stage_idle;
		}
	}
}

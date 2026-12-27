// @flags /O2 /Ob1 /arch:SSE /Gr
/* Handles checkpoint requests and answers scripts that ask whether combat is clear.
   Scripts start and cancel requests through g_checkpoint_sequence_globals.
   Start at checkpoint_sequence_update, at the end of the file. It runs each tick.
   Ordinary requests wait for checkpoint_can_save to report safety. Forced and cutscene requests
   skip that test. During a cutscene only a cutscene request can proceed.
   checkpoint_is_combat_clear checks combat alone and leaves the pending request unchanged. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include "slot_handler.h"
#include "game_loop.h"
#include "player_datum.h"
#include "object_datum.h"
#include "checkpoint_sequence.h"
#include "cutscene_state.h"
#include "items.h"
#include "effect_instances.h"
#include "unit_object_type.h"
#include "ai.h"
#include "player_lifecycle.h"
#include "vehicles.h"
#include "main_requests.h"
#include "game_time.h"

enum
{
	k_checkpoint_required_safe_checks = 3
};

#define k_checkpoint_cooldown_seconds 10.0f
#define k_checkpoint_check_interval_seconds 0.33f
#define k_checkpoint_timeout_seconds 8.0f

// The cooldown start tick travels with the saved game. NONE means there is no cooldown.
long *g_checkpoint_cooldown_start_time;

/* Returns true if a projectile exists and writes the first projectile's object index. */
bool __stdcall projectile_find_first(long *projectile_index);
/* Returns the index of the first awake actor that threatens a player, or NONE. See ai.cpp. */
long ai_find_actor_threatening_player(bool is_respawn_check);

// Converts seconds to game ticks, rounded to the nearest whole tick.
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

// Returns true if the cooldown has never started or more than ten seconds have passed since it started.
// A save during a playing cutscene leaves the cooldown unchanged.
PRIVATE inline bool checkpoint_cooldown_is_over(void)
{
	if (*g_checkpoint_cooldown_start_time == NONE ||
		game_time_clock_tick_count() > *g_checkpoint_cooldown_start_time + game_seconds_to_ticks_round(k_checkpoint_cooldown_seconds))
		return true;
	return false;
}

// Reserves space in the game state for the tick when the checkpoint cooldown starts.
// @retail 0x225f80
void checkpoint_sequence_allocate(void)
{
	g_checkpoint_cooldown_start_time = (long *)game_state_reserve_block("unknown", "unknown", sizeof(long));
}

// Clears the checkpoint cooldown and cancels any pending request at the start of a map.
// @retail 0x225fc0
void checkpoint_sequence_reset(void)
{
	*g_checkpoint_cooldown_start_time = NONE;
	g_checkpoint_sequence_globals.stage = _checkpoint_stage_idle;
}

// Tells scripts whether combat is clear for a checkpoint. Skips the cooldown, player condition,
// revert and vehicle checks in checkpoint_can_save and leaves the last reported blocking object alone.
// @retail 0x225fe0
bool checkpoint_is_combat_clear(void)
{
	long blocking_object_index;

	if (projectile_find_first(&blocking_object_index) || items_find_detonating(&blocking_object_index) ||
		effects_any_near_player() || units_find_attacking_or_dying(&blocking_object_index) ||
		ai_has_checkpoint_threat(&blocking_object_index))
	{
		return false;
	}
	return true;
}

// Tells whether the checkpoint cooldown is still in effect, including the tick exactly ten seconds after it began.
// @retail 0x226270
bool checkpoint_cooldown_is_active(void)
{
	return !checkpoint_cooldown_is_over();
}

// Restore body vitality and clear body stun only for players below full health.
// The checkpoint sequence does this before requesting a save outside a playing cutscene.
// @retail 0x2262d0
void checkpoint_restore_player_vitality(void)
{
	s_record_pool_iterator iterator;
	s_player_datum *player;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->unit_index != NONE)
		{
			s_object_common_datum *unit = (s_object_common_datum *)unit_try_and_get(player->unit_index);

			if (unit && 1.0f > unit->body_vitality)
			{
				unit->body_vitality = 1.0f;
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

		// Stop at the first obstacle so the reported object explains this failed check.
		if (actor_index != NONE)
		{
			g_checkpoint_sequence_globals.blocking_object_index =
				((s_actor_view *)g_actors->data)[actor_index & k_record_pool_index_mask].unit_index;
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
		// g_local_player_assignments points at the start of the state of all players, which has this flag too.
		else if (g_local_player_assignments->any_player_dead)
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

// Advances a pending checkpoint request until it requests a save, times out or is canceled. Ordinary requests need
// consecutive safe checks. Forced and cutscene requests skip those checks. During a cutscene only a
// cutscene save can proceed. Other requests wait without changing their start time.
// @retail 0x226050
void checkpoint_sequence_update(void)
{
	s_cutscene_globals *cutscene = g_cutscene_globals;

	if (cutscene && cutscene->is_playing)
	{
		// Saving while the cutscene is playing leaves player health and the last save tick alone.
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

		// A revert cancels an immediate save.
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
				// Require three safe checks in a row. Any danger restarts the count.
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
				g_checkpoint_sequence_globals.retry_delay_ticks =
					real_to_long(game_time->ticks_per_second * k_checkpoint_check_interval_seconds);
			}
		}

		if (save)
		{
			g_checkpoint_sequence_globals.stage = _checkpoint_stage_idle;
			checkpoint_restore_player_vitality();
			main_request_checkpoint_save();
			*g_checkpoint_cooldown_start_time = g_game_time_globals->game_time;
			return;
		}

		// A third consecutive safe check on the timeout tick has already requested a save and returned.
		// Only a wait-until-safe request can keep retrying.
		if (g_checkpoint_sequence_globals.stage != _checkpoint_stage_wait_until_safe &&
			(real)(game_time->game_time - g_checkpoint_sequence_globals.start_time) *
				game_time->seconds_per_tick >= k_checkpoint_timeout_seconds)
		{
			g_checkpoint_sequence_globals.stage = _checkpoint_stage_idle;
		}
	}
}

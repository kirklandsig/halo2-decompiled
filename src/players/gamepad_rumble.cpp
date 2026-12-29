// @flags /O2 /arch:SSE /Gr
/* Drives the rumble motors of the gamepads. Each local player has a constant rumble level and up to eight timed
   effects. Camera shake adds the same motor levels for all players.
   rumble_advance_gamepad_effects adds it all up each frame and sets the levels of each gamepad. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include <string.h>
#include "gamepad_rumble.h"
#include "input_gamepads.h"
#include "tag_function.h"
#include "damage.h"
#include "damage_screen_response.h"
#include "layout_checks.h"
#include "player_datum.h"
#include "simulation_view_records.h"
#include "simulation_world_and_updates.h"
#include "value_limits.h"

enum
{
	_rumble_motor_left = 0,
	_rumble_motor_right = 1
};

#define k_rumble_maximum_motor_level 65535.0f
#define k_rumble_second_timer_offset ((long)offsetof(s_player_rumble_state, timers) + (long)sizeof(real))

s_rumble_globals *g_rumble_state;

/* While this is set, the main loop skips game ticks, drawing, sound and rumble. Nothing in the source sets it. */
bool g_main_loop_suspended;

/* Stores the requested motor levels for the next input update. Signed-in players who disable
   vibration get zero on both motors. The original inlines input_set_gamepad_rumble here. */
PRIVATE inline void input_set_gamepad_rumbler_state_inline(short gamepad_index, word left, word right)
{
	bool enabled = true;

	if (TEST_FIELD_BIT(g_player_slots[gamepad_index].signed_in))
		enabled = !TEST_FIELD_BIT(g_player_slots[gamepad_index].settings.vibration_disabled);

	if (enabled)
	{
		g_input_globals.rumble[gamepad_index].left = left;
		g_input_globals.rumble[gamepad_index].right = right;
	}
	else
	{
		g_input_globals.rumble[gamepad_index].left = 0;
		g_input_globals.rumble[gamepad_index].right = 0;
	}
}

/* Returns true when the simulation is initialized, has a world and is waiting to run without
   being halted. The original inlines simulation_is_waiting_to_run here. */
PRIVATE inline bool simulation_is_waiting_to_run_inlined(void)
{
	bool result = false;

	if (g_simulation_initialized && !g_simulation_halted)
	{
		c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;

		if (world->role != _world_unused)
			result = world->connection_state != _world_connection_running;
	}
	return result;
}

// Rounds a motor level to the nearest whole number.
PRIVATE __forceinline word real_to_word_round(real motor_level)
{
	long result;

	__asm
	{
		fld motor_level
		fistp result
	}
	return (word)result;
}

// Allocates game state storage for all local players and shared rumble levels.
// @retail 0x2229d0
void rumble_allocate_player_states(void)
{
	g_rumble_state = (s_rumble_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_rumble_globals));
}

// Clears motor levels and timers and marks every player effect slot empty with a scale of one.
// @retail 0x222a10
void rumble_reset_player_effects(void)
{
	s_rumble_globals *rumble_state = g_rumble_state;

	memset(rumble_state, 0, sizeof(*rumble_state));
	for (long local_player_index = 0; local_player_index < k_local_player_limit; local_player_index++)
	{
		for (long slot_index = 0; slot_index < k_rumble_effect_slot_count; slot_index++)
		{
			rumble_state->entries[local_player_index].items[slot_index].definition_index = NONE;
			rumble_state->entries[local_player_index].items[slot_index].effect_index = NONE;
			rumble_state->entries[local_player_index].items[slot_index].scale = 1.0f;
		}
	}
}

// Clears all rumble effects and requests zero motor levels when the map ends.
// @retail 0x222a60
void rumble_stop_on_map_exit(void)
{
	rumble_clear_all();
}

// Empties every effect slot and zeros all motor levels for the next input update.
// @retail 0x222d80
void rumble_clear_all(void)
{
	s_rumble_globals *rumble_state = g_rumble_state;
	long gamepad_index;

	memset(rumble_state, 0, sizeof(*rumble_state));
	for (long local_player_index = 0; local_player_index < k_local_player_limit; local_player_index++)
	{
		for (long slot_index = 0; slot_index < k_rumble_effect_slot_count; slot_index++)
		{
			rumble_state->entries[local_player_index].items[slot_index].definition_index = NONE;
			rumble_state->entries[local_player_index].items[slot_index].effect_index = NONE;
			rumble_state->entries[local_player_index].items[slot_index].scale = 1.0f;
		}
	}
	for (gamepad_index = 0; gamepad_index < k_maximum_gamepads; gamepad_index++)
		input_set_gamepad_rumbler_state_inline(gamepad_index, 0, 0);
}

// Starts a timed rumble effect in the slot with the longest running timer. Empty slots also accumulate time.
// If timers tie, the first slot wins.
// @retail 0x222cb0
void rumble_player_play_effect(
	long local_player_index,
	long definition_index,
	long effect_index,
	real scale)
{
	if (definition_index != NONE && effect_index != NONE)
	{
		s_player_rumble_state *player_state = &g_rumble_state->entries[local_player_index];
		long oldest_slot = 0;
		real oldest_time = player_state->timers[0];
		long slot_index;

		for (slot_index = 1; slot_index < k_rumble_effect_slot_count; slot_index++)
		{
			if (player_state->timers[slot_index] > oldest_time)
			{
				oldest_slot = slot_index;
				oldest_time = player_state->timers[slot_index];
			}
		}
		player_state->items[oldest_slot].scale = scale;
		player_state->items[oldest_slot].definition_index = definition_index;
		player_state->items[oldest_slot].effect_index = effect_index;
		player_state->timers[oldest_slot] = 0.0f;
	}
}

/* Clamps the curve input to [0, 1]. The volatile writes store 1 before testing the upper bound
   to match the original's code. */
PRIVATE __forceinline void rumble_clamp_motor_fraction(real *clamped_fraction, real fraction)
{
	if (0.0f > fraction)
		*(real volatile *)clamped_fraction = 0.0f;
	else
	{
		*(real volatile *)clamped_fraction = 1.0f;
		if (!(fraction > 1.0f))
			*(real volatile *)clamped_fraction = fraction;
	}
}

// Returns the levels of one player's left and right motor, from 0 to 65535. Each motor samples its effect curve
// at the elapsed fraction of its duration. The scaled effects add to the player's constant levels and the
// shared camera shake.
// @retail 0x222e90
s_gamepad_rumble rumble_player_evaluate(s_player_rumble_state *player_state)
{
	s_gamepad_rumble result;
	real motors[k_rumble_motor_count];
	long slot_index;

	motors[_rumble_motor_left] = player_state->base_left_motor;
	motors[_rumble_motor_right] = player_state->base_right_motor;
	for (slot_index = 0; slot_index < k_rumble_effect_slot_count; slot_index++)
	{
		s_active_rumble_effect *active_effect = &player_state->items[slot_index];

		if (active_effect->definition_index != NONE && active_effect->effect_index != NONE)
		{
			// effect_index selects one of the tag's responses to the damage. The camera chose the first that fits
			// the state of the player's shields.
			s_damage_definition *definition =
				(s_damage_definition *)g_tag_instances[active_effect->definition_index & k_tag_index_mask].bytes;
			real elapsed_seconds = player_state->timers[slot_index];

			if (active_effect->effect_index >= 0 && active_effect->effect_index < definition->response_count)
			{
				s_damage_screen_response *effect = &definition->responses[active_effect->effect_index];
				long motor_index;

				for (motor_index = 0; motor_index < k_rumble_motor_count; motor_index++)
				{
					s_rumble_motor *motor = &effect->motors[motor_index];

					if (motor->duration > elapsed_seconds)
					{
						real fraction = elapsed_seconds / motor->duration;

						rumble_clamp_motor_fraction(&fraction, fraction);
						motors[motor_index] += tag_function_evaluate_fraction(&motor->function, fraction,
							1.0f) * active_effect->scale;
					}
				}
			}
		}
	}

	// Shared camera shake contributes even when all damage effects have ended.
	if (g_rumble_state->shake_scale != 0.0f)
	{
		motors[_rumble_motor_left] += g_rumble_state->shake_left_motor * g_rumble_state->shake_scale;
		motors[_rumble_motor_right] += g_rumble_state->shake_right_motor * g_rumble_state->shake_scale;
	}

	// Convert the sum to the gamepad's unsigned motor range.
	motors[_rumble_motor_left] *= k_rumble_maximum_motor_level;
	result.left = real_to_word_round(PIN(motors[_rumble_motor_left], 0.0f, k_rumble_maximum_motor_level));
	motors[_rumble_motor_right] *= k_rumble_maximum_motor_level;
	result.right = real_to_word_round(PIN(motors[_rumble_motor_right], 0.0f, k_rumble_maximum_motor_level));
	return result;
}

// Calculates gamepad rumble levels from each local player's effects, advances the timers by unscaled frame seconds,
// then sets the levels for that player's enabled gamepad.
// During suspension or while the simulation waits to run, leaves timers alone and requests zero levels for every pad.
// An ordinary game pause mutes output separately in input_send_rumble.
// @retail 0x222a70
void rumble_advance_gamepad_effects(real seconds)
{
	bool updated[k_maximum_gamepads];
	memset(updated, 0, sizeof(updated));
	long gamepad_index;

	if (!g_main_loop_suspended && !simulation_is_waiting_to_run_inlined())
	{
		long local_player_index = 0;
		// The cursor stays on each player's second timer. Subtracting its offset gives the player record.
		real *second_timer = g_rumble_state->entries[0].timers + 1;
		long const *player_assignment = g_local_player_assignments->players_by_user;

		for (; local_player_index < k_local_player_limit; local_player_index++, player_assignment++,
			second_timer += sizeof(s_player_rumble_state) / sizeof(real))
		{
			s_player_rumble_state *player_state =
				(s_player_rumble_state *)((byte *)second_timer - k_rumble_second_timer_offset);
			s_gamepad_rumble levels = rumble_player_evaluate(player_state);
			long player_index = NONE;
			if (local_player_index != NONE)
				player_index = *player_assignment;
			long slot_index;

			// Age empty slots too so the next hit can reuse the oldest slot.
			/* The original adds the operands for the second timer in reverse order. */
			for (slot_index = 0; slot_index < k_rumble_effect_slot_count; slot_index++)
				second_timer[slot_index - 1] = slot_index == 1 ? seconds + second_timer[slot_index - 1] :
					second_timer[slot_index - 1] + seconds;

			if (player_index != NONE)
			{
				s_player_datum *player =
					(s_player_datum *)(g_player_records->data + (player_index & k_player_slot_mask) * (long)sizeof(s_player_datum));

				if (player->controller_index != NONE)
				{
					bool enabled = true;

					if (TEST_FIELD_BIT(g_player_slots[player->controller_index].signed_in))
						enabled = !TEST_FIELD_BIT(g_player_slots[player->controller_index].settings.vibration_disabled);
					if (enabled)
					{
						input_set_gamepad_rumble((short)player->controller_index, levels.left, levels.right);
						updated[player->controller_index] = true;
					}
				}
			}
		}
	}

	// Silence any controller that did not receive fresh levels this frame.
	for (gamepad_index = 0; gamepad_index < k_maximum_gamepads; gamepad_index++)
	{
		if (!updated[gamepad_index])
			input_set_gamepad_rumbler_state_inline(gamepad_index, 0, 0);
	}
}

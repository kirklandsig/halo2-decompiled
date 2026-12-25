// @flags /O2 /arch:SSE /Gr
/* Each local player has a constant rumble level and up to eight timed effects.
   Camera shake adds the same motor levels for all players. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include <string.h>
#include "gamepad_rumble.h"
#include "input_gamepads.h"
#include "tag_function.h"

s_rumble_globals *g_rumble_state;

#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))

/* Each gamepad motor level ranges from 0 to 65535. */
struct s_rumble_state
{
	word left;
	word right;
};

struct s_input_globals;

/* The input globals hold motor levels for four gamepads. */
struct s_input_globals_rumble_view
{
	byte unknown000[0x19c];
	s_rumble_state rumble[4];
};

/* Duration is in seconds. The function gives the motor level over that interval. */
struct s_rumble_motor
{
	real duration;
	byte function[8];
};

/* The left motor comes first, followed by the right motor. */
struct s_rumble_effect
{
	byte unknown00[0x24];
	s_rumble_motor motors[2];
	byte unknown3c[0x4c - 0x3c];
};

/* Each slot identifies a tag and an index into its effect list. */
struct s_rumble_definition
{
	byte unknown00[0x6c];
	long effect_count;
	s_rumble_effect *effects;
};

struct s_rumble_player
{
	byte unknown00[0x24];
	long gamepad_index;
};

bool g_main_loop_suspended;

/* The original inlines input_set_gamepad_rumble here. Signed-in players who disable vibration
   get zero on both motors. */
PRIVATE inline void input_set_gamepad_rumbler_state_inline(short gamepad_index, word left, word right)
{
	bool enabled = true;

	if (TEST_FIELD_BIT(g_player_slots[gamepad_index].signed_in))
		enabled = !TEST_FIELD_BIT(g_player_slots[gamepad_index].settings.vibration_disabled);

	if (enabled)
	{
		((s_input_globals_rumble_view *)&g_input_globals)->rumble[gamepad_index].left = left;
		((s_input_globals_rumble_view *)&g_input_globals)->rumble[gamepad_index].right = right;
	}
	else
	{
		((s_input_globals_rumble_view *)&g_input_globals)->rumble[gamepad_index].left = 0;
		((s_input_globals_rumble_view *)&g_input_globals)->rumble[gamepad_index].right = 0;
	}
}

/* The original inlines simulation_is_waiting_to_run here. It tests whether the simulation
   has a world and is waiting to run without being halted. */
PRIVATE inline bool simulation_is_waiting_to_run_inlined(void)
{
	bool result = false;

	if (g_simulation_initialized && !g_simulation_halted)
	{
		long *world = (long *)g_simulation_shared_game;

		if (world[2])
			result = world[6] != 4;
	}
	return result;
}

PRIVATE __forceinline word real_to_word_round(real value)
{
	long result;

	__asm
	{
		fld value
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
	s_rumble_globals *data = g_rumble_state;

	memset(data, 0, sizeof(*data));
	for (long i = 0; i < 4; i++)
	{
		for (long j = 0; j < 8; j++)
		{
			data->entries[i].items[j].definition_index = NONE;
			data->entries[i].items[j].effect_index = NONE;
			data->entries[i].items[j].scale = 1.0f;
		}
	}
}

// Clears all rumble effects and stops every gamepad motor when the map ends.
// @retail 0x222a60
void rumble_stop_on_map_exit(void)
{
	rumble_clear_all();
}

// Empties every effect slot, zeros all levels and stops both motors of every gamepad.
// @retail 0x222d80
void rumble_clear_all(void)
{
	s_rumble_globals *data = g_rumble_state;
	long gamepad_index;

	memset(data, 0, sizeof(*data));
	for (long i = 0; i < 4; i++)
	{
		for (long j = 0; j < 8; j++)
		{
			data->entries[i].items[j].definition_index = NONE;
			data->entries[i].items[j].effect_index = NONE;
			data->entries[i].items[j].scale = 1.0f;
		}
	}
	for (gamepad_index = 0; gamepad_index < 4; gamepad_index++)
		input_set_gamepad_rumbler_state_inline(gamepad_index, 0, 0);
}

// The effect takes the slot with the longest running timer. Empty slots also accumulate time.
// If timers tie, the first slot wins.
// @retail 0x222cb0
void rumble_player_play_effect(
	long player_index,
	long definition_index,
	long effect_index,
	real scale)
{
	if (definition_index != NONE && effect_index != NONE)
	{
		s_player_rumble_state *entry = &g_rumble_state->entries[player_index];
		long oldest = 0;
		real oldest_time = entry->timers[0];
		long i;

		for (i = 1; i < 8; i++)
		{
			if (entry->timers[i] > oldest_time)
			{
				oldest = i;
				oldest_time = entry->timers[i];
			}
		}
		entry->items[oldest].scale = scale;
		entry->items[oldest].definition_index = definition_index;
		entry->items[oldest].effect_index = effect_index;
		entry->timers[oldest] = 0.0f;
	}
}

/* Written this way to match the original's code. */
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

// Each motor samples its effect curve at the elapsed fraction of its duration.
// The scaled effects add to the player's constant levels and the shared camera shake.
// @retail 0x222e90
s_rumble_state rumble_player_evaluate(
	s_player_rumble_state *entry)
{
	s_rumble_state result;
	real motors[2];
	long i;

	motors[0] = entry->base_left_motor;
	motors[1] = entry->base_right_motor;
	for (i = 0; i < 8; i++)
	{
		s_active_rumble_effect *item = &entry->items[i];

		if (item->definition_index != NONE && item->effect_index != NONE)
		{
			s_rumble_definition *definition = (s_rumble_definition *)g_tag_instances[item->definition_index & 0xffff].bytes;
			real time = entry->timers[i];

			if (item->effect_index >= 0 && item->effect_index < definition->effect_count)
			{
				s_rumble_effect *effect = &definition->effects[item->effect_index];
				long motor_index;

				for (motor_index = 0; motor_index < 2; motor_index++)
				{
					s_rumble_motor *motor = &effect->motors[motor_index];

					if (motor->duration > time)
					{
						real fraction = time / motor->duration;

						rumble_clamp_motor_fraction(&fraction, fraction);
						motors[motor_index] += tag_function_evaluate_fraction(motor->function, fraction, 1.0f) * item->scale;
					}
				}
			}
		}
	}
	if (g_rumble_state->shake_scale != 0.0f)
	{
		motors[0] += g_rumble_state->shake_left_motor * g_rumble_state->shake_scale;
		motors[1] += g_rumble_state->shake_right_motor * g_rumble_state->shake_scale;
	}
	motors[0] *= 65535.0f;
	result.left = real_to_word_round(PIN(motors[0], 0.0f, 65535.0f));
	motors[1] *= 65535.0f;
	result.right = real_to_word_round(PIN(motors[1], 0.0f, 65535.0f));
	return result;
}

// Evaluates local rumble effects, advances their timers and silences gamepads that receive no update. While
// the main loop is suspended or the simulation waits to run, timers stand still and every gamepad is silent.
// @retail 0x222a70
void rumble_advance_gamepad_effects(
	real seconds)
{
	bool updated[4];
	memset(updated, 0, sizeof(updated));
	long gamepad_index;

	if (!g_main_loop_suspended && !simulation_is_waiting_to_run_inlined())
	{
		long i = 0;
		real *second_timer = g_rumble_state->entries[0].timers + 1;
		long const *player_assignment = g_local_player_assignments->entries;

		for (; i < 4; i++, player_assignment++, second_timer += sizeof(s_player_rumble_state) / sizeof(real))
		{
			s_player_rumble_state *entry = (s_player_rumble_state *)((byte *)second_timer - 0x64);
			s_rumble_state state = rumble_player_evaluate(entry);
			long player_index = NONE;
			if (i != NONE)
				player_index = *player_assignment;
			long j;

			/* The second timer adds the operands in reverse order. Written this way to match the original's code. */
			for (j = 0; j < 8; j++)
				second_timer[j - 1] = j == 1 ? seconds + second_timer[j - 1] : second_timer[j - 1] + seconds;

			if (player_index != NONE)
			{
				s_rumble_player *player = (s_rumble_player *)(g_player_records->data + (player_index & 0xffff) * 0x21c);

				if (player->gamepad_index != NONE)
				{
					bool enabled = true;

					if (TEST_FIELD_BIT(g_player_slots[player->gamepad_index].signed_in))
						enabled = !TEST_FIELD_BIT(g_player_slots[player->gamepad_index].settings.vibration_disabled);
					if (enabled)
					{
						input_set_gamepad_rumble((short)player->gamepad_index, state.left, state.right);
						updated[player->gamepad_index] = true;
					}
				}
			}
		}
	}
	for (gamepad_index = 0; gamepad_index < 4; gamepad_index++)
	{
		if (!updated[gamepad_index])
			input_set_gamepad_rumbler_state_inline(gamepad_index, 0, 0);
	}
}

// @flags /O2 /arch:SSE /Gr
/* The time that a round has left, overtime included, and a time as text. */

#include "game_time_conversion.h"
#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "game_engine_round_clock.h"
#include "unicode_string_format.h"
#include "game_engine_events.h"
#include "game_engine_shared_rules.h"
#include "game_loop.h"

#define FLOOR(n, floor) ((n) < (floor) ? (floor) : (n))

enum
{
	k_last_single_digit = 9,
	k_round_clock_adjustment_event = 0x25
};

// Writes a time as minutes and seconds, with a space in place of 0 minutes.
// @retail 0x161be0
void game_engine_format_time(long seconds, word *text)
{
	word minutes_text[k_engine_text_capacity];
	word seconds_text[k_engine_text_capacity];
	long minutes = seconds / k_seconds_per_minute;
	long remainder = seconds - minutes * k_seconds_per_minute;

	minutes_text[0] = 0;
	seconds_text[0] = 0;
	if (minutes == 0)
	{
		unicode_string_format(minutes_text, (const word *)L" ");
	}
	else
	{
		unicode_string_format(minutes_text, (const word *)L"%d", minutes);
	}
	if (remainder <= k_last_single_digit)
	{
		unicode_string_format(seconds_text, (const word *)L"0%d", remainder);
	}
	else
	{
		unicode_string_format(seconds_text, (const word *)L"%d", remainder);
	}
	unicode_string_format(text, (const word *)L"%s:%s", minutes_text, seconds_text);
}

bool g_game_engine_clock_change_announced;

// Returns the ticks left in the round. The game mode can change this number for overtime.
// With announce_changes set, the mode also updates its overtime. The first call in which the mode changes the
// number is announced, except on distributed clients. A later call with announce_changes set, in which the mode
// leaves the number as it is, allows the next announcement.
// @retail 0x162470
long game_engine_round_ticks_remaining(bool announce_changes)
{
	long time_limit = g_current_game->round_time_limit;
	long elapsed = FLOOR(g_game_time_globals->game_time - g_multiplayer_match_state->round_start_time, 0);
	long time_left = FLOOR(g_game_time_globals->ticks_per_second * time_limit - elapsed, 0);
	long unadjusted_ticks_left = time_left;

	time_left = g_game_engine_table[g_multiplayer_match_state->engine_index]->get_round_ticks_remaining(
		time_left, announce_changes, true);
	if (announce_changes)
	{
		if (time_left != unadjusted_ticks_left)
		{
			if (!g_game_engine_clock_change_announced)
			{
				s_event event;

				game_engine_event_initialize_inline(&event, _game_event_group_general, k_round_clock_adjustment_event);
				if (g_current_game->simulation_mode != _simulation_distributed_client)
				{
					simulation_event_send_game_engine(&event);
					game_engine_event_dispatch(&event);
				}
				g_game_engine_clock_change_announced = true;
			}
		}
		else
		{
			g_game_engine_clock_change_announced = false;
		}
	}
	return time_left;
}

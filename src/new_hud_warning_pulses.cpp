// @flags /O1 /Oi /arch:SSE /Gr
/* Starts the flashing of the HUD's warning icons, with the sound that belongs to each. */

#include "hud_status.h"
#include "base_definitions.h"
#include "globals.h"
#include "new_hud_warning_pulses.h"
#include "hs_game_evaluators.h"
#include "game_time_conversion.h"
#include "sound_play_requests.h"
#include "new_hud_state_and_layouts.h"

#define k_shortest_first_flash_seconds 0.25f

// Returns the HUD settings for one warning icon.
PRIVATE __forceinline s_hud_warning_icon_definition *new_hud_get_warning_definition(
	s_hud_globals_definition const *hud_settings, long icon_index)
{
	s_hud_warning_icon_definition *definitions = hud_settings->warning_icons;
	return &definitions[icon_index];
}

// Makes a warning icon flash flash_count times. Its first flash ends together with the current flash of the
// first other icon that flashes, or half a second later if less than a quarter second is left of that one.
// An icon that flashes already only takes the larger count. The sound plays only on a fresh start outside a
// fade. cancelled_icon names an icon to stop or is NONE.
// @retail 0x2007b3
void new_hud_flash_warning_icon(long user_index, long icon_index, long flash_count, long cancelled_icon)
{
	/* The original keeps both parameters on the stack; taking the address does that here. */
	long const *flash_count_reference = &flash_count;
	long const *cancelled_icon_reference = &cancelled_icon;
	long flash_ticks = game_time_seconds_to_ticks(k_warning_icon_flash_seconds);
	s_new_hud_user *user_state = &g_new_hud_state->users[user_index];
	s_interface_pulse *pulse = user_state->pulses + icon_index;
	for (long other_index = 0; other_index < k_hud_warning_icon_count; other_index++)
	{
		s_interface_pulse *other_pulse = user_state->pulses + other_index;
		if (other_index != icon_index && other_pulse->flash_ticks)
		{
			long other_ticks = other_pulse->flash_ticks;
			if ((real)other_ticks * g_game_time_globals->seconds_per_tick < k_shortest_first_flash_seconds)
				flash_ticks += other_ticks;
			else
				flash_ticks = other_ticks;
			break;
		}
	}
	if (pulse->flash_ticks)
	{
		long flashes_left = pulse->flashes_left;
		pulse->flashes_left = (char)(*flash_count_reference > flashes_left ? *flash_count_reference : flashes_left);
	}
	else
	{
		if (icon_index >= 0 && icon_index < g_hud_tag_settings->warning_icon_count)
		{
			s_hud_warning_icon_definition *icon = new_hud_get_warning_definition(g_hud_tag_settings, icon_index);
			// The volatile read fetches the sound index before the fade test as in the original.
			long warning_sound = *(volatile long *)&icon->sound_tag_index;
			if (warning_sound != NONE && !pulse->fade_ticks)
				sound_play_nonspatial(1.0f, warning_sound);
		}
		pulse->flashes_left = (char)*flash_count_reference;
		pulse->flash_ticks = (char)flash_ticks;
	}
	if (*cancelled_icon_reference != NONE)
	{
		s_interface_pulse *cancelled_pulse = user_state->pulses + *cancelled_icon_reference;
		cancelled_pulse->fade_ticks = 0;
		cancelled_pulse->flashes_left = 0;
		cancelled_pulse->flash_ticks = 0;
	}
}

// @flags /O1 /Oi /arch:SSE /Gr
/* Starts the flashing of the HUD's warning icons, with the sound that belongs to each. */

#include "hud_status.h"
#include "base_definitions.h"
#include "globals.h"
#include "new_hud_warning_pulses.h"
#include "hs_game_evaluators.h"
#include "game_time_conversion.h"
#include "sound_play_requests.h"

PRIVATE __forceinline s_hud_warning_icon_definition *new_hud_get_warning_definition(byte *hud_settings, long icon_index)
{
    s_hud_warning_icon_definition *definitions = *(s_hud_warning_icon_definition **)(hud_settings + 0x404);
    return &definitions[icon_index];
}

// Starts a half-second flash or matches the first other flashing icon's timer, adding half a second
// if less than a quarter second remains. An active icon only takes the larger repeat count.
// The sound plays only on a fresh start outside a fade. cancelled_icon names an icon to stop or is NONE.
// @retail 0x2007b3
void new_hud_flash_warning_icon(long user_index, long icon_index, long flash_count, long cancelled_icon)
{
    /* Written this way to match the original's code. */
    long const *flash_count_reference = &flash_count;
    long const *cancelled_icon_reference = &cancelled_icon;
    long flash_ticks = game_time_seconds_to_ticks(0.5f);
    s_new_hud_user *user_state = &((s_new_hud_globals *)g_new_hud_state)->users[user_index];
    s_interface_pulse *pulse = user_state->pulses + icon_index;
    for (long other_index = 0; other_index < 9; other_index++)
    {
        s_interface_pulse *other_pulse = user_state->pulses + other_index;
        if (other_index != icon_index && other_pulse->delay)
        {
            long other_ticks = other_pulse->delay;
            if ((real)other_ticks * g_game_time_globals->seconds_per_tick < 0.25f)
                flash_ticks += other_ticks;
            else
                flash_ticks = other_ticks;
            break;
        }
    }
    if (pulse->delay)
    {
        long flashes_left = pulse->repeats;
        pulse->repeats = (char)(*flash_count_reference > flashes_left ? *flash_count_reference : flashes_left);
    }
    else
    {
        if (icon_index >= 0 && icon_index < g_hud_tag_settings->warning_icon_count)
        {
            s_hud_warning_icon_definition *icon = new_hud_get_warning_definition((byte *)g_hud_tag_settings, icon_index);
            long warning_sound = *(volatile long *)&icon->sound_index;
            if (warning_sound != NONE && !pulse->is_fading)
                sound_play_nonspatial(1.0f, warning_sound);
        }
        pulse->repeats = (char)*flash_count_reference;
        pulse->delay = (char)flash_ticks;
    }
    if (*cancelled_icon_reference != NONE)
    {
        s_interface_pulse *cancelled_pulse = user_state->pulses + *cancelled_icon_reference;
        cancelled_pulse->is_fading = false;
        cancelled_pulse->repeats = 0;
        cancelled_pulse->delay = 0;
    }
}

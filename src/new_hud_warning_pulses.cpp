// @flags /O1 /Oi /arch:SSE /Gr
/* Starts the flashing of the HUD's warning icons, with the sound that belongs to each. */

#include "base_definitions.h"
#include "globals.h"

struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_new_hud_state;

/* new_hud_warning_icons_update counts down each flash and repeat. It uses the is_fading byte
   as a fade timer, which only needs a zero test here. */
struct s_hud_warning_pulse
{
    char delay_ticks;
    bool is_fading;
    char repeat_count;
    byte field_3;
};

struct s_hud_warning_icon_definition
{
    byte field_0[0x18];
    long sound_index;
};

PRIVATE __forceinline s_hud_warning_icon_definition *new_hud_get_warning_definition(byte *hud_settings, long icon_index)
{
    s_hud_warning_icon_definition *definitions = *(s_hud_warning_icon_definition **)(hud_settings + 0x404);
    return &definitions[icon_index];
}

long game_time_seconds_to_ticks(real seconds);
long sound_play_nonspatial(real scale, long tag_index);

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
    byte *user_state = (byte *)g_new_hud_state + user_index * 0x6c;
    s_hud_warning_pulse *pulse = (s_hud_warning_pulse *)(user_state + 0x2c) + icon_index;
    for (long other_index = 0; other_index < 9; other_index++)
    {
        s_hud_warning_pulse *other_pulse = (s_hud_warning_pulse *)(user_state + 0x2c) + other_index;
        if (other_index != icon_index && other_pulse->delay_ticks)
        {
            long other_ticks = other_pulse->delay_ticks;
            if ((real)other_ticks * g_game_time_globals->rate < 0.25f)
                flash_ticks += other_ticks;
            else
                flash_ticks = other_ticks;
            break;
        }
    }
    if (pulse->delay_ticks)
    {
        long flashes_left = pulse->repeat_count;
        pulse->repeat_count = (char)(*flash_count_reference > flashes_left ? *flash_count_reference : flashes_left);
    }
    else
    {
        if (icon_index >= 0 && icon_index < *(long *)((byte *)g_hud_tag_settings + 0x400))
        {
            s_hud_warning_icon_definition *icon = new_hud_get_warning_definition((byte *)g_hud_tag_settings, icon_index);
            long warning_sound = *(volatile long *)&icon->sound_index;
            if (warning_sound != NONE && !pulse->is_fading)
                sound_play_nonspatial(1.0f, warning_sound);
        }
        pulse->repeat_count = (char)*flash_count_reference;
        pulse->delay_ticks = (char)flash_ticks;
    }
    if (*cancelled_icon_reference != NONE)
    {
        s_hud_warning_pulse *cancelled_pulse = (s_hud_warning_pulse *)(user_state + 0x2c) + *cancelled_icon_reference;
        cancelled_pulse->is_fading = false;
        cancelled_pulse->repeat_count = 0;
        cancelled_pulse->delay_ticks = 0;
    }
}

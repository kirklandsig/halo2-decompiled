// @flags /O1 /Oi /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"

struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_new_hud_state;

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

PRIVATE __forceinline s_hud_warning_icon_definition *new_hud_get_warning_definition(byte *arg_0, long arg_1)
{
    s_hud_warning_icon_definition *local_0 = *(s_hud_warning_icon_definition **)(arg_0 + 0x404);
    return &local_0[arg_1];
}

long game_time_seconds_to_ticks(real arg_0);
long sound_play_nonspatial(real arg_0, long arg_1);

// Starts or extends an icon flash, plays its sound when needed and optionally cancels another warning.
// @retail 0x2007b3
void new_hud_flash_warning_icon(long arg_0, long arg_1, long arg_2, long arg_3)
{
    long const *local_0 = &arg_2;
    long const *local_1 = &arg_3;
    long local_2 = game_time_seconds_to_ticks(0.5f);
    byte *local_3 = (byte *)g_new_hud_state + arg_0 * 0x6c;
    s_hud_warning_pulse *local_4 = (s_hud_warning_pulse *)(local_3 + 0x2c) + arg_1;
    for (long local_5 = 0; local_5 < 9; local_5++)
    {
        s_hud_warning_pulse *local_6 = (s_hud_warning_pulse *)(local_3 + 0x2c) + local_5;
        if (local_5 != arg_1 && local_6->delay_ticks)
        {
            long local_7 = local_6->delay_ticks;
            if ((real)local_7 * g_game_time_globals->rate < 0.25f)
                local_2 += local_7;
            else
                local_2 = local_7;
            break;
        }
    }
    if (local_4->delay_ticks)
    {
        long local_8 = local_4->repeat_count;
        local_4->repeat_count = (char)(*local_0 > local_8 ? *local_0 : local_8);
    }
    else
    {
        if (arg_1 >= 0 && arg_1 < *(long *)((byte *)g_hud_tag_settings + 0x400))
        {
            s_hud_warning_icon_definition *local_9 = new_hud_get_warning_definition((byte *)g_hud_tag_settings, arg_1);
            long local_10 = *(volatile long *)&local_9->sound_index;
            if (local_10 != NONE && !local_4->is_fading)
                sound_play_nonspatial(1.0f, local_10);
        }
        local_4->repeat_count = (char)*local_0;
        local_4->delay_ticks = (char)local_2;
    }
    if (*local_1 != NONE)
    {
        s_hud_warning_pulse *local_11 = (s_hud_warning_pulse *)(local_3 + 0x2c) + *local_1;
        local_11->is_fading = false;
        local_11->repeat_count = 0;
        local_11->delay_ticks = 0;
    }
}

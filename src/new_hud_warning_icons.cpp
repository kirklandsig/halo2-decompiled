// @flags /O1 /Oi /Oy- /arch:SSE /Gr
#include "view_context_storage.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "map_marker_lists.h"
#include "globals.h"
#include <string.h>

struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_new_hud_state;
extern point3f *g_color_rgb_green;
extern real const g_45dc0c;

struct s_shader_player_values
{
    s_color_bits marker_color;
    point3f secondary_marker_color;
    real value18;
    real marker_opacity;
    real icon_timer_fraction;
    real value24;
    byte unknown28[0x70 - 0x28];
    real user_values[4];
};
extern s_shader_player_values g_interface_draw_inputs;

struct s_interface_pulse
{
    char delay;
    char ticks;
    char repeats;
    byte unknown03;
};

struct s_float_rect
{
    real x0;
    real x1;
    real y0;
    real y1;
};

struct s_widget_quad;
void new_hud_get_anchor_position(long arg_0, point2f *arg_1);
real new_hud_icon_pulse_fraction(s_interface_pulse const *arg_0, bool arg_1);
real new_hud_icon_pulse_scale(s_interface_pulse const *arg_0, bool arg_1);
void interface_render_textured_widget(s_widget_quad const *arg_0, s_float_rect const *arg_1,
    long arg_2, long arg_3, long arg_4);

// Center the active sprites in a row and advance by half the pulsed width on each side.
// The separate 2.0f at 0x45dc0c keeps the advance in XMM3 and the half height in XMM4.
// @retail 0x200462
void new_hud_warning_icons_draw(long arg_0)
{
    byte *local_0 = (byte *)g_new_hud_state + arg_0 * 0x6c;
    real local_2 = 0.0f;
    dword local_3 = 0;
    long entry_index;
    for (entry_index = 0; entry_index < 9; entry_index++)
    {
        s_interface_pulse *local_6 = (s_interface_pulse *)(local_0 + 0x2c) + entry_index;
        byte *local_5 = *(byte **)((byte *)g_hud_tag_settings + 0x404) + entry_index * 0x1c;
        if (*(long *)(local_5 + 4) == NONE || *(long *)(local_5 + 0xc) == NONE ||
            (!local_6->delay && !local_6->ticks))
            continue;
        byte *local_7 = g_tag_instances[*(long *)(local_5 + 4) & 0xffff].bytes;
        long sprite_index = NONE;
        real local_9 = 1.0f;
        if (*(short *)(local_5 + 0x10) >= 0 && *(short *)(local_5 + 0x10) < *(long *)(local_7 + 0x3c))
        {
            byte *local_10 = *(byte **)(local_7 + 0x40) + *(short *)(local_5 + 0x10) * 0x3c;
            sprite_index = *(short *)(local_10 + 0x20);
            if (*(long *)(local_10 + 0x34) > 0)
            {
                byte *local_11 = *(byte **)(local_10 + 0x38);
                local_9 = *(real *)(local_11 + 0xc) - *(real *)(local_11 + 8);
            }
        }
        else if (*(short *)(local_5 + 0x10) == 0 && *(long *)(local_7 + 0x3c) == 0 && *(long *)(local_7 + 0x44) > 0)
            sprite_index = 0;
        if (sprite_index != NONE)
        {
            local_3 |= 1 << entry_index;
            real local_12 = new_hud_icon_pulse_scale(local_6, true);
            byte *local_13 = *(byte **)(local_7 + 0x48) + sprite_index * 0x74;
            local_2 += local_12 * ((real)*(short *)(local_13 + 4) * local_9);
        }
    }
    point2f local_14;
    new_hud_get_anchor_position(4, &local_14);
    local_14.x -= local_2 * 0.5f;
    local_14.y += 50.0f;
    for (entry_index = 0; entry_index < 9; entry_index++)
    {
        byte *local_16 = *(byte **)((byte *)g_hud_tag_settings + 0x404) + entry_index * 0x1c;
        if (!(local_3 & (1 << entry_index)))
            continue;
        byte *local_17 = g_tag_instances[*(long *)(local_16 + 4) & 0xffff].bytes;
        short local_18 = *(short *)(local_16 + 0x10);
        long bitmap_index = NONE;
        s_float_rect local_19 = {0.0f, 1.0f, 0.0f, 1.0f};
        if (local_18 >= 0 && local_18 < *(long *)(local_17 + 0x3c))
        {
            byte *local_20 = *(byte **)(local_17 + 0x40) + local_18 * 0x3c;
            bitmap_index = *(short *)(local_20 + 0x20);
            if (*(long *)(local_20 + 0x34) > 0)
            {
                byte *sprite = *(byte **)(local_20 + 0x38);
                local_19 = *(s_float_rect *)(sprite + 8);
            }
        }
        else if (local_18 == 0 && *(long *)(local_17 + 0x3c) == 0 && *(long *)(local_17 + 0x44) > 0)
            bitmap_index = 0;
        if (bitmap_index == NONE)
            continue;
        byte *local_21 = *(byte **)(local_17 + 0x48) + bitmap_index * 0x74;
        s_interface_pulse *local_22 = (s_interface_pulse *)(local_0 + 0x2c) + entry_index;
        real local_23 = new_hud_icon_pulse_scale(local_22, true);
        real local_24 = (local_19.x1 - local_19.x0) * (real)*(short *)(local_21 + 4) * 0.5f;
        real local_25 = (local_19.y1 - local_19.y0) * (real)*(short *)(local_21 + 6) * 0.5f;
        local_14.x += local_24 * local_23;
        point2f local_27[4];
        local_27[0].x = local_14.x - local_24;
        local_27[0].y = local_14.y - local_25;
        local_27[1].x = local_14.x + local_24;
        local_27[1].y = local_14.y - local_25;
        local_27[2].x = local_14.x + local_24;
        local_27[2].y = local_14.y + local_25;
        local_27[3].x = local_14.x - local_24;
        local_27[3].y = local_14.y + local_25;
        g_interface_draw_inputs.marker_color = *player_get_marker_color(g_render_view_storage.view_context.local_user);
        g_interface_draw_inputs.secondary_marker_color = *g_color_rgb_green;
        g_interface_draw_inputs.value18 = 0.0f;
        g_interface_draw_inputs.icon_timer_fraction = (real)local_22->delay * g_game_time_globals->rate * g_45dc0c;
        g_interface_draw_inputs.marker_opacity = new_hud_icon_pulse_fraction(local_22, false) * g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user];
        interface_render_textured_widget((s_widget_quad const *)local_27, &local_19,
            *(long *)(local_16 + 4), bitmap_index, *(long *)(local_16 + 0xc));
        local_14.x += local_24 * local_23;
    }
}

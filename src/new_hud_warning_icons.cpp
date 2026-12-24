// @flags /O1 /Oi /Oy- /arch:SSE /Gr
/* Draws the warning icons of the HUD, such as those for low ammunition, in a row below the view's center. */

#include "view_context_storage.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "map_marker_lists.h"
#include "globals.h"
#include <string.h>

struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_new_hud_state;
extern point3f *g_color_rgb_green;
extern real const g_hud_warning_flash_timer_scale;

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

/* a warning icon: ticks left of the current flash, ticks left of its fade out, and flashes left */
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
void new_hud_get_anchor_position(long anchor_index, point2f *position);
real new_hud_icon_pulse_fraction(s_interface_pulse const *pulse, bool rising);
real new_hud_icon_pulse_scale(s_interface_pulse const *pulse, bool enabled);
void interface_render_textured_widget(s_widget_quad const *quad, s_float_rect const *texture_bounds,
    long bitmap_tag, long bitmap_index, long shader_tag);

// Draws the warning icons of a local player that flash or fade out, in a centered row 50 pixels below the
// center anchor. An icon keeps its size while it fades, but the room it takes in the row closes. g_hud_warning_flash_timer_scale is
// 2.0, so the timer value is the part left of a half-second flash.
// @retail 0x200462
void new_hud_warning_icons_draw(long user_index)
{
    byte *user_state = (byte *)g_new_hud_state + user_index * 0x6c;
    real total_width = 0.0f;
    dword shown_icons = 0;
    long entry_index;
    for (entry_index = 0; entry_index < 9; entry_index++)
    {
        s_interface_pulse *pulse = (s_interface_pulse *)(user_state + 0x2c) + entry_index;
        byte *icon = *(byte **)((byte *)g_hud_tag_settings + 0x404) + entry_index * 0x1c;
        if (*(long *)(icon + 4) == NONE || *(long *)(icon + 0xc) == NONE ||
            (!pulse->delay && !pulse->ticks))
            continue;
        byte *bitmap_tag = g_tag_instances[*(long *)(icon + 4) & 0xffff].bytes;
        long sprite_index = NONE;
        real width_fraction = 1.0f;
        if (*(short *)(icon + 0x10) >= 0 && *(short *)(icon + 0x10) < *(long *)(bitmap_tag + 0x3c))
        {
            byte *sequence = *(byte **)(bitmap_tag + 0x40) + *(short *)(icon + 0x10) * 0x3c;
            sprite_index = *(short *)(sequence + 0x20);
            if (*(long *)(sequence + 0x34) > 0)
            {
                byte *first_sprite = *(byte **)(sequence + 0x38);
                width_fraction = *(real *)(first_sprite + 0xc) - *(real *)(first_sprite + 8);
            }
        }
        else if (*(short *)(icon + 0x10) == 0 && *(long *)(bitmap_tag + 0x3c) == 0 && *(long *)(bitmap_tag + 0x44) > 0)
            sprite_index = 0;
        if (sprite_index != NONE)
        {
            shown_icons |= 1 << entry_index;
            real icon_scale = new_hud_icon_pulse_scale(pulse, true);
            byte *bitmap = *(byte **)(bitmap_tag + 0x48) + sprite_index * 0x74;
            total_width += icon_scale * ((real)*(short *)(bitmap + 4) * width_fraction);
        }
    }
    point2f position;
    new_hud_get_anchor_position(4, &position);
    position.x -= total_width * 0.5f;
    position.y += 50.0f;
    for (entry_index = 0; entry_index < 9; entry_index++)
    {
        byte *shown_icon = *(byte **)((byte *)g_hud_tag_settings + 0x404) + entry_index * 0x1c;
        if (!(shown_icons & (1 << entry_index)))
            continue;
        byte *shown_bitmap_tag = g_tag_instances[*(long *)(shown_icon + 4) & 0xffff].bytes;
        short sequence_index = *(short *)(shown_icon + 0x10);
        long bitmap_index = NONE;
        s_float_rect texture_bounds = {0.0f, 1.0f, 0.0f, 1.0f};
        if (sequence_index >= 0 && sequence_index < *(long *)(shown_bitmap_tag + 0x3c))
        {
            byte *shown_sequence = *(byte **)(shown_bitmap_tag + 0x40) + sequence_index * 0x3c;
            bitmap_index = *(short *)(shown_sequence + 0x20);
            if (*(long *)(shown_sequence + 0x34) > 0)
            {
                byte *sprite = *(byte **)(shown_sequence + 0x38);
                texture_bounds = *(s_float_rect *)(sprite + 8);
            }
        }
        else if (sequence_index == 0 && *(long *)(shown_bitmap_tag + 0x3c) == 0 && *(long *)(shown_bitmap_tag + 0x44) > 0)
            bitmap_index = 0;
        if (bitmap_index == NONE)
            continue;
        byte *shown_bitmap = *(byte **)(shown_bitmap_tag + 0x48) + bitmap_index * 0x74;
        s_interface_pulse *shown_pulse = (s_interface_pulse *)(user_state + 0x2c) + entry_index;
        real row_scale = new_hud_icon_pulse_scale(shown_pulse, true);
        real half_width = (texture_bounds.x1 - texture_bounds.x0) * (real)*(short *)(shown_bitmap + 4) * 0.5f;
        real half_height = (texture_bounds.y1 - texture_bounds.y0) * (real)*(short *)(shown_bitmap + 6) * 0.5f;
        position.x += half_width * row_scale;
        point2f corners[4];
        corners[0].x = position.x - half_width;
        corners[0].y = position.y - half_height;
        corners[1].x = position.x + half_width;
        corners[1].y = position.y - half_height;
        corners[2].x = position.x + half_width;
        corners[2].y = position.y + half_height;
        corners[3].x = position.x - half_width;
        corners[3].y = position.y + half_height;
        g_interface_draw_inputs.marker_color = *player_get_marker_color(g_render_view_storage.view_context.local_user);
        g_interface_draw_inputs.secondary_marker_color = *g_color_rgb_green;
        g_interface_draw_inputs.value18 = 0.0f;
        g_interface_draw_inputs.icon_timer_fraction = (real)shown_pulse->delay * g_game_time_globals->rate * g_hud_warning_flash_timer_scale;
        g_interface_draw_inputs.marker_opacity = new_hud_icon_pulse_fraction(shown_pulse, false) * g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user];
        interface_render_textured_widget((s_widget_quad const *)corners, &texture_bounds,
            *(long *)(shown_icon + 4), bitmap_index, *(long *)(shown_icon + 0xc));
        position.x += half_width * row_scale;
    }
}

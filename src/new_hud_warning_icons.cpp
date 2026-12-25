// @flags /O1 /Oi /Oy- /arch:SSE /Gr
/* Draws the warning icons of the HUD, such as those for low ammunition, in a row below the view's center. */

#include "bitmap_sequences.h"
#include "hud_status.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "interface_draw_inputs.h"
#include "real_math_types.h"
#include "map_marker_lists.h"
#include "globals.h"
#include <string.h>
#include "new_hud_warning_icons.h"
#include "hs_game_evaluators.h"
#include "timed_effects.h"
#include "sound_level_constants.h"
#include "new_hud_anchors.h"
#include "new_hud_state_and_layouts.h"
#include "interface_bitmap_quad.h"

struct s_float_rect
{
    real x0;
    real x1;
    real y0;
    real y1;
};

// Draws the warning icons of a local player that flash or fade out, in a centered row 50 pixels below the
// center anchor. An icon fades at full size before its space in the row closes.
// g_hud_warning_flash_timer_scale is 2.0, so the timer measures time left in half-second units.
// @retail 0x200462
void new_hud_warning_icons_draw(long user_index)
{
    s_new_hud_user *user_state = &((s_new_hud_globals *)g_new_hud_state)->users[user_index];
    real total_width = 0.0f;
    dword shown_icons = 0;
    long entry_index;
    for (entry_index = 0; entry_index < 9; entry_index++)
    {
        s_interface_pulse *pulse = user_state->pulses + entry_index;
        s_hud_warning_icon_definition *icon = &g_hud_tag_settings->warning_icons[entry_index];
        if (icon->bitmap_index == NONE || icon->shader_index == NONE ||
            (!pulse->delay && !pulse->ticks))
            continue;
        s_bitmap_tag *bitmap_tag = g_tag_instances[icon->bitmap_index & 0xffff].group;
        long sprite_index = NONE;
        real width_fraction = 1.0f;
        if (icon->sequence_index >= 0 && icon->sequence_index < bitmap_tag->sequence_count)
        {
            s_bitmap_sequence *sequence = &bitmap_tag->sequences[icon->sequence_index];
            sprite_index = sequence->first_bitmap;
            if (sequence->sprite_count > 0)
            {
                s_bitmap_sprite *first_sprite = sequence->sprites;
                width_fraction = first_sprite->bounds.x1 - first_sprite->bounds.x0;
            }
        }
        else if (icon->sequence_index == 0 && bitmap_tag->sequence_count == 0 && bitmap_tag->bitmap_count > 0)
            sprite_index = 0;
        if (sprite_index != NONE)
        {
            shown_icons |= 1 << entry_index;
            real icon_scale = new_hud_icon_pulse_scale(pulse, true);
            s_bitmap_element *bitmap = &bitmap_tag->bitmaps[sprite_index];
            total_width += icon_scale * ((real)bitmap->width * width_fraction);
        }
    }
    point2f position;
    new_hud_get_anchor_position(4, &position);
    position.x -= total_width * 0.5f;
    position.y += 50.0f;
    for (entry_index = 0; entry_index < 9; entry_index++)
    {
        s_hud_warning_icon_definition *shown_icon = &g_hud_tag_settings->warning_icons[entry_index];
        if (!(shown_icons & (1 << entry_index)))
            continue;
        s_bitmap_tag *shown_bitmap_tag = (s_bitmap_tag *)(g_tag_instances[*(long *)((byte *)shown_icon + 4) & 0xffff].bytes);
        short sequence_index = shown_icon->sequence_index;
        long bitmap_index = NONE;
        s_float_rect texture_bounds = {0.0f, 1.0f, 0.0f, 1.0f};
        if (sequence_index >= 0 && sequence_index < *(long *)((byte *)shown_bitmap_tag + 0x3c))
        {
            s_bitmap_sequence *shown_sequence = &shown_bitmap_tag->sequences[sequence_index];
            bitmap_index = shown_sequence->first_bitmap;
            if (shown_sequence->sprite_count > 0)
            {
                s_bitmap_sprite *sprite = shown_sequence->sprites;
                texture_bounds = *(s_float_rect *)&sprite->bounds;
            }
        }
        else if (sequence_index == 0 && shown_bitmap_tag->sequence_count == 0 && shown_bitmap_tag->bitmap_count > 0)
            bitmap_index = 0;
        if (bitmap_index == NONE)
            continue;
        s_bitmap_element *shown_bitmap = (s_bitmap_element *)(*(byte **)((byte *)shown_bitmap_tag + 0x48) + bitmap_index * 0x74);
        s_interface_pulse *shown_pulse = user_state->pulses + entry_index;
        real row_scale = new_hud_icon_pulse_scale(shown_pulse, true);
        real half_width = (texture_bounds.x1 - texture_bounds.x0) * (real)shown_bitmap->width * 0.5f;
        real half_height = (texture_bounds.y1 - texture_bounds.y0) * (real)shown_bitmap->height * 0.5f;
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
        g_interface_draw_inputs.marker_color = *(color3f const *)player_get_marker_color(g_render_view_storage.view_context.local_user);
        g_interface_draw_inputs.secondary_marker_color = *g_color_rgb_green;
        g_interface_draw_inputs.marker_input = 0.0f;
        g_interface_draw_inputs.icon_timer_fraction = (real)shown_pulse->delay * g_game_time_globals->seconds_per_tick * g_hud_warning_flash_timer_scale;
        g_interface_draw_inputs.marker_opacity = new_hud_icon_pulse_fraction(shown_pulse, false) * g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user];
        interface_render_textured_widget((s_widget_quad const *)corners, &texture_bounds,
            *(long *)((byte *)shown_icon + 4), bitmap_index, *(long *)((byte *)shown_icon + 0xc));
        position.x += half_width * row_scale;
    }
}

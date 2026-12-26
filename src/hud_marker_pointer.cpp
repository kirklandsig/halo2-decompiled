// @flags /O1 /arch:SSE /Gr
/* A HUD pointer aims down at an onscreen target or outward at the edge of the view.
   Its height tells the HUD how far back to place the icons and their border. */

#include "hud_marker_icons.h"
#include "base_definitions.h"
#include "globals.h"
#include "view_context_storage.h"
#include "bitmap_sequences.h"
#include "point2f_normalize.h"
#include "hud_marker_pointer.h"
#include "interface_bitmap_quad.h"

#include "interface_draw_inputs.h"

/* An s_marker_list as the pointer reads it. */
struct s_hud_marker_pointer_view
{
	bool never_fades;
	byte unknown01[3];
	long label_index;
	byte unknown08[0x24 - 8];
	color3f primary_color;
	point3f secondary_color;
	real alpha;
	real fill_fraction;
};
CHECK_OFFSET(s_hud_marker_pointer_view, primary_color, offsetof(s_marker_list, primary_color));
CHECK_OFFSET(s_hud_marker_pointer_view, fill_fraction, offsetof(s_marker_list, fill_fraction));

/* An s_hud_marker_icon_placement as the pointer reads it. */
struct s_hud_marker_pointer_placement
{
	real forward_i;
	real forward_j;
	real x;
	real y;
	real size;
	bool is_at_edge;
	byte unknown15[3];
	real fade;
	real unknown1c;
	real scale;
};
CHECK_OFFSET(s_hud_marker_pointer_placement, scale, offsetof(s_hud_marker_icon_placement, scale));

/* Draws the pointer of a marker. The result is its scaled height in pixels, or zero if no bitmap is available.
   Even a fully transparent pointer reserves its height. */
// @retail 0x24e9c7
real hud_marker_draw_pointer(s_hud_marker_pointer_view const *marker, s_hud_marker_pointer_placement const *placement)
{
	real result = 0.0f;
	if (g_hud_tag_settings && marker->label_index >= 0 && marker->label_index < g_hud_tag_settings->label_count)
	{
		s_hud_marker_label_definition *label = &g_hud_tag_settings->labels[marker->label_index];
		long bitmap_tag_index = label->bitmap_index;
		if (bitmap_tag_index != NONE && label->shader_index != NONE)
		{
			s_bitmap_tag *group = (s_bitmap_tag *)g_tag_instances[bitmap_tag_index & 0xffff].bytes;
			short sequence_index = label->sequence_index;
			box2f bounds;
			// The sequence selects the bitmap. Its first sprite supplies only the bounds.
			long first_bitmap = NONE;
			bounds.x0 = 0.0f;
			bounds.x1 = 1.0f;
			bounds.y0 = 0.0f;
			bounds.y1 = 1.0f;
			if (sequence_index >= 0 && sequence_index < group->sequence_count)
			{
				s_bitmap_sequence *sequence = &group->sequences[sequence_index];
				first_bitmap = sequence->first_bitmap;
				if (sequence->sprite_count)
				{
					s_bitmap_sprite *sprite = sequence->sprites;
					bounds = sprite->bounds;
				}
			}
			else if (sequence_index == 0 && group->sequence_count == 0 && group->bitmap_count > 0)
			{
				first_bitmap = 0;
			}
			if (first_bitmap != NONE)
			{
				s_bitmap_element *bitmap = &group->bitmaps[first_bitmap];

				/* The width_multiplier of the pointer and the direction across it. */
				real scale = placement->scale;
				point2f across;
				across.x = -placement->forward_j;
				across.y = placement->forward_i;
				// placement->size is zero onscreen and one at the edge, where the width doubles.
				real width_multiplier = placement->size + 1.0f;
				planar_scale(&across, width_multiplier, &across);
				long height = (long)((bounds.y1 - bounds.y0) * bitmap->height * scale);
				long half_width = (long)((bounds.x1 - bounds.x0) * bitmap->width * scale) / 2;

				/* Corners 2 and 3 straddle the marker point at the tip of the pointer.
				   Corners 0 and 1 lie one pointer height back from them. */
				point2f points[4];
				result = (real)height;
				real offset_x, offset_y;
				points[0] = *(point2f const *)&placement->x;
				offset_x = -(placement->forward_i * (real)height);
				offset_y = -(placement->forward_j * (real)height);
				points[0].x += offset_x;
				points[0].y += offset_y;
				offset_x = -((real)half_width * across.x);
				offset_y = -((real)half_width * across.y);
				points[0].x += offset_x;
				points[0].y += offset_y;
				points[1] = *(point2f const *)&placement->x;
				offset_x = -(placement->forward_i * (real)height);
				offset_y = -(placement->forward_j * (real)height);
				points[1].x += offset_x;
				points[1].y += offset_y;
				points[1].x += (real)half_width * across.x;
				points[1].y += (real)half_width * across.y;
				points[2] = *(point2f const *)&placement->x;
				points[2].x += (real)half_width * across.x;
				points[2].y += (real)half_width * across.y;
				points[3] = *(point2f const *)&placement->x;
				offset_x = -((real)half_width * across.x);
				offset_y = -((real)half_width * across.y);
				points[3].x += offset_x;
				points[3].y += offset_y;

				g_interface_draw_inputs.marker_color = marker->primary_color;
				g_interface_draw_inputs.secondary_marker_color = marker->secondary_color;
				g_interface_draw_inputs.marker_input = 0.0f;
				g_interface_draw_inputs.marker_fill_fraction = marker->fill_fraction;
				real alpha;
				// A marker that never fades shows at the edge too but keeps the player's HUD opacity.
				if (marker->never_fades)
					alpha = g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user] * marker->alpha;
				else if (!placement->is_at_edge)
					alpha = (1.0f - placement->fade) *
						g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user] * marker->alpha;
				else
					alpha = 0.0f;
				g_interface_draw_inputs.marker_opacity = alpha;
				interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
					bitmap_tag_index, first_bitmap, label->shader_index);
			}
		}
	}
	return result;
}

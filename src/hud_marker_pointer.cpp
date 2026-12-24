// @flags /O1 /arch:SSE /Gr
/* A HUD pointer aims down at an onscreen target or outward at the edge of the view.
   Its height tells the HUD how far back to place the icons and their border. */

#include "base_definitions.h"
#include "globals.h"
#include "view_context_storage.h"
#include "bitmap_sequences.h"
#include "point2f_normalize.h"

struct s_float_rect;
struct s_widget_quad;
void interface_render_textured_widget(s_widget_quad const *quad, s_float_rect const *coordinates,
	long bitmap_tag, long bitmap_index, long shader_index);
#include "interface_draw_inputs.h"

/* The marker's label index selects a pointer bitmap and shader from the HUD settings. */
struct s_hud_marker_pointer_definition
{
	long unknown00;
	long bitmap_index;
	long unknown08;
	long shader_index;
	short sequence_index;
	byte unknown12[0x24 - 0x12];
};

struct s_hud_marker_pointer_table
{
	byte unknown00[0x408];
	long count;
	s_hud_marker_pointer_definition *entries;
};

/* The marker list supplies both colors. The point field holds the secondary color. */
struct s_hud_marker_pointer_view
{
	bool use_full_alpha;
	byte unknown01[3];
	long kind;
	byte unknown08[0x24 - 8];
	color3f color;
	point3f point;
	real alpha;
	real fill_fraction;
};

struct s_hud_marker_pointer_placement
{
	real forward_i;
	real forward_j;
	real x;
	real y;
	real size;
	bool hidden;
	byte unknown15[3];
	real fade;
	real unknown1c;
	real scale;
};

/* The result is the scaled height in pixels, or zero if no bitmap is available.
   Even a fully transparent pointer reserves its height. */
// @retail 0x24e9c7
real hud_marker_draw_pointer(s_hud_marker_pointer_view const *marker, s_hud_marker_pointer_placement const *placement)
{
	real result = 0.0f;
	if (g_hud_tag_settings && marker->kind >= 0 && marker->kind < ((s_hud_marker_pointer_table *)g_hud_tag_settings)->count)
	{
		s_hud_marker_pointer_definition *kind = &((s_hud_marker_pointer_table *)g_hud_tag_settings)->entries[marker->kind];
		long bitmap_index = kind->bitmap_index;
		if (bitmap_index != NONE && kind->shader_index != NONE)
		{
			s_bitmap_sequence_tag_view *group = (s_bitmap_sequence_tag_view *)g_tag_instances[bitmap_index & 0xffff].bytes;
			short sequence_index = kind->sequence_index;
			box2f bounds;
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
				s_bitmap_dimensions *bitmap = &group->bitmaps[first_bitmap];
				real scale = placement->scale;
				point2f across;
				across.x = -placement->forward_j;
				across.y = placement->forward_i;
				// At the edge, size is one. This doubles only the width.
				real size = placement->size + 1.0f;
				planar_scale(&across, size, &across);
				long height = (long)((bounds.y1 - bounds.y0) * bitmap->height * scale);
				long half_width = (long)((bounds.x1 - bounds.x0) * bitmap->width * scale) / 2;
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
				g_interface_draw_inputs.marker_color = marker->color;
				g_interface_draw_inputs.secondary_marker_color = marker->point;
				g_interface_draw_inputs.value18 = 0.0f;
				g_interface_draw_inputs.marker_fill_fraction = marker->fill_fraction;
				real alpha;
				// Full alpha skips hiding and fading but keeps the player's HUD opacity.
				if (marker->use_full_alpha)
					alpha = g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user] * marker->alpha;
				else if (!placement->hidden)
					alpha = (1.0f - placement->fade) * g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user] * marker->alpha;
				else
					alpha = 0.0f;
				g_interface_draw_inputs.marker_opacity = alpha;
				interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
					bitmap_index, first_bitmap, kind->shader_index);
			}
		}
	}
	return result;
}

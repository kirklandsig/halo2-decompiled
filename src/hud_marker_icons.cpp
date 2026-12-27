// @flags /O1 /Oi /Gr /arch:SSE
// The HUD draws player and objective icons next to the pointer of a marker, the sign that shows where a player or
// an objective is. Two icons sit side by side over a target and share a center at the edge of the view.

#include "bitmap_sequences.h"
#include "base_definitions.h"
#include "hud_marker_icons.h"
#include "globals.h"
#include "view_context_storage.h"
#include "interface_bitmap_quad.h"
#include "new_hud_state_and_layouts.h"

// Draws the marker's icons and returns the number eligible for drawing so the border can fit them.
// The count includes icons with the required sequences even if the second pass cannot find a bitmap.
// Only icons sent to the renderer take a position.
// @retail 0x24ecae
long __stdcall hud_marker_draw_icons(s_marker_list const *list, s_hud_marker_icon_placement const *placement,
	real pointer_height)
{
	/* Which icons have a sequence for where the target is. */
	dword eligible_icons = 0;
	long count = 0;
	long index;
	for (index = 0; index < list->count; ++index)
	{
		long kind_index = list->items[index].kind;
		if (g_hud_tag_settings && kind_index >= 0 && kind_index < g_hud_tag_settings->image_count)
		{
			s_hud_marker_icon_definition const *kind = &g_hud_tag_settings->images[kind_index];
			if (kind->bitmap_index != NONE && kind->shader_index != NONE &&
				(!placement->is_at_edge || kind->edge_sequence != NONE) &&
				(!placement->is_blocked || kind->blocked_sequence != NONE) &&
				kind->sequence_index != NONE)
			{
				eligible_icons |= 1UL << index;
				++count;
			}
		}
	}
	if (count != 0 && count <= k_hud_marker_icon_capacity)
	{
		point2f center = placement->position;
		long submitted = 0;
		real center_distance;
		// Half the diagonal clears the pointer at any angle.
		if (placement->is_at_edge)
			center_distance = (real)(sqrt(k_marker_icon_half_diagonal_squared) * placement->scale + pointer_height);
		else
			center_distance = placement->scale * k_marker_icon_half_size + pointer_height + 1.0f;
		real shift_x = -(placement->forward_i * center_distance);
		real shift_y = -(placement->forward_j * center_distance);
		center.x += shift_x;
		center.y += shift_y;
		for (index = 0; index < list->count; ++index)
		{
			if (eligible_icons & (1UL << index))
			{
				s_hud_marker_icon_definition const *kind = &g_hud_tag_settings->images[list->items[index].kind];
				s_bitmap_tag const *group =
					g_tag_instances[kind->bitmap_index & k_tag_index_mask].bitmap;
				long sequence_index = placement->is_at_edge ? kind->edge_sequence :
					placement->is_blocked ? kind->blocked_sequence : kind->sequence_index;

				/* Center a sprite on the icon's origin. A whole bitmap uses its registration point instead. */
				long bitmap_index;
				box2f bounds;
				point2f pivot;
				if (sequence_index >= 0 && sequence_index < group->sequence_count)
				{
					s_bitmap_sequence const *sequence = &group->sequences[sequence_index];
					bitmap_index = sequence->first_bitmap;
					s_bitmap_element const *bitmap = &group->bitmaps[bitmap_index];
					if (sequence->sprite_count > 0)
					{
						s_bitmap_sprite const *sprite = sequence->sprites;
						bounds = sprite->bounds;
						pivot.x = (bounds.x0 + bounds.x1) * 0.5f;
						pivot.y = (bounds.y0 + bounds.y1) * 0.5f;
					}
					else
					{
						bounds.x0 = 0.0f;
						bounds.x1 = 1.0f;
						bounds.y0 = 0.0f;
						bounds.y1 = 1.0f;
						pivot.x = (real)bitmap->registration_point[0] / bitmap->width;
						pivot.y = (real)bitmap->registration_point[1] / bitmap->height;
					}
				}
				else if (sequence_index == 0 && group->sequence_count == 0 && group->bitmap_count > 0)
				{
					// With no sequences, index zero selects the first whole bitmap.
					bitmap_index = 0;
					s_bitmap_element const *bitmap = group->bitmaps;
					bounds.x0 = 0.0f;
					bounds.x1 = 1.0f;
					bounds.y0 = 0.0f;
					bounds.y1 = 1.0f;
					pivot.x = (real)bitmap->registration_point[0] / bitmap->width;
					pivot.y = (real)bitmap->registration_point[1] / bitmap->height;
				}
				else
					continue;
				if (bitmap_index == NONE)
					continue;
				s_bitmap_element const *bitmap = &group->bitmaps[bitmap_index];

				/* The place of the icon: two stand side by side over a target. */
				real alpha = 1.0f;
				if (placement->fading && kind->edge_sequence == NONE)
					alpha = 1.0f - placement->fade;
				point2f origin;
				if (!placement->is_at_edge && count != 1)
				{
					real side = submitted != 0 ? 0.5f : -0.5f;
					origin.x = placement->scale * side * k_marker_icon_size + center.x;
					origin.y = center.y;
				}
				else
					origin = center;
				point2f points[k_quad_corner_count];
				for (long corner = 0; corner < k_quad_corner_count; ++corner)
				{
					bool top = corner == _quad_top_left || corner == _quad_top_right;
					bool right = corner == _quad_top_right || corner == _quad_bottom_right;
					points[corner] = origin;
					real dy;
					if (top)
						dy = bounds.y0 - pivot.y;
					else
						dy = bounds.y1 - pivot.y;
					real dx;
					if (right)
						dx = bounds.x1 - pivot.x;
					else
						dx = bounds.x0 - pivot.x;
					real width = (real)bitmap->width * placement->scale;
					real height = (real)bitmap->height * placement->scale;
					points[corner].x += width * dx;
					points[corner].y += height * dy;
				}

				/* The colors and the timer of the icon. */
				g_interface_draw_inputs.marker_color = list->items[index].primary_color.rgb;
				// The input for the second color is declared as a point.
				g_interface_draw_inputs.secondary_marker_color = *(point3f const *)&list->items[index].secondary_color.rgb;
				g_interface_draw_inputs.marker_input = 0.0f;
				g_interface_draw_inputs.marker_opacity =
					g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user] * list->alpha * alpha;
				g_interface_draw_inputs.icon_timer_fraction = list->items[index].timer_fraction;
				g_interface_draw_inputs.widget_inputs[k_player_icon_opacity_input] = 1.0f;
				new_hud_set_colored_player(list->items[index].player_index);
				// The points form the widget quad. The bounds select the part of the bitmap it displays.
				interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
					kind->bitmap_index, bitmap_index, kind->shader_index);
				++submitted;
			}
		}
	}
	return count;
}

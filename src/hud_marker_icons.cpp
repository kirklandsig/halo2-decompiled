// @flags /O1 /Oi /Gr /arch:SSE
// The HUD draws player and objective icons next to a marker's pointer. Two icons sit
// side by side over a target and share a center at the edge of the view.

#include "base_definitions.h"
#include "hud_marker_icons.h"
#include "globals.h"
#include "view_context_storage.h"
#include "interface_bitmap_quad.h"
#include "new_hud_state_and_layouts.h"

// The returned count sizes the border. It includes every eligible icon even if its bitmap
// cannot be found later. Drawing requires one or two eligible icons.
// @retail 0x24ecae
long __stdcall hud_marker_draw_icons(s_marker_list const *list, s_hud_marker_icon_placement const *placement, real offset)
{
	dword mask = 0;
	long count = 0;
	long index;
	for (index = 0; index < list->count; ++index)
	{
		long kind_index = list->items[index].kind;
		if (g_hud_tag_settings && kind_index >= 0 && kind_index < ((s_hud_marker_definitions *)g_hud_tag_settings)->image_count)
		{
			s_hud_marker_icon_definition const *kind = &((s_hud_marker_definitions *)g_hud_tag_settings)->images[kind_index];
			if (kind->bitmap_index != NONE && kind->shader_index != NONE &&
				(!placement->hidden || kind->hidden_sequence != NONE) &&
				(!placement->alternate || kind->alternate_sequence != NONE) &&
				kind->sequence_index != NONE)
			{
				mask |= 1UL << index;
				++count;
			}
		}
	}
	if (count != 0 && count <= 2)
	{
		point2f center = placement->position;
		long drawn = 0;
		// At the edge, half the diagonal of a 32-pixel square clears the pointer at any angle.
		if (placement->hidden)
			offset = (real)(sqrt(512.0) * placement->scale + offset);
		else
			offset = placement->scale * 16.0f + offset + 1.0f;
		real shift_x = -(placement->forward_i * offset);
		real shift_y = -(placement->forward_j * offset);
		center.x += shift_x;
		center.y += shift_y;
		for (index = 0; index < list->count; ++index)
		{
			if (mask & (1UL << index))
			{
				s_hud_marker_icon_definition const *kind = &((s_hud_marker_definitions *)g_hud_tag_settings)->images[list->items[index].kind];
				s_hud_marker_bitmap_group const *group = (s_hud_marker_bitmap_group *)g_tag_instances[kind->bitmap_index & 0xffff].bytes;
				long sequence_index = placement->hidden ? kind->hidden_sequence :
					placement->alternate ? kind->alternate_sequence : kind->sequence_index;
				long bitmap_index;
				box2f bounds;
				point2f pivot;
				if (sequence_index >= 0 && sequence_index < group->sequence_count)
				{
					s_hud_marker_sequence const *sequence = &group->sequences[sequence_index];
					bitmap_index = sequence->first_bitmap;
					s_hud_marker_bitmap const *bitmap = &group->bitmaps[bitmap_index];
					if (sequence->sprite_count > 0)
					{
						s_hud_marker_sprite const *sprite = sequence->sprites;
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
						pivot.x = (real)bitmap->pivot_x / bitmap->width;
						pivot.y = (real)bitmap->pivot_y / bitmap->height;
					}
				}
				else if (sequence_index == 0 && group->sequence_count == 0 && group->bitmap_count > 0)
				{
					// With no sequences, index zero selects the first whole bitmap.
					bitmap_index = 0;
					s_hud_marker_bitmap const *bitmap = group->bitmaps;
					bounds.x0 = 0.0f;
					bounds.x1 = 1.0f;
					bounds.y0 = 0.0f;
					bounds.y1 = 1.0f;
					pivot.x = (real)bitmap->pivot_x / bitmap->width;
					pivot.y = (real)bitmap->pivot_y / bitmap->height;
				}
				else
					continue;
				if (bitmap_index == NONE)
					continue;
				s_hud_marker_bitmap const *bitmap = &group->bitmaps[bitmap_index];
				real alpha = 1.0f;
				if (placement->fading && kind->hidden_sequence == NONE)
					alpha = 1.0f - placement->fade;
				point2f origin;
				if (!placement->hidden && count != 1)
				{
					real side = drawn != 0 ? 0.5f : -0.5f;
					origin.x = placement->scale * side * 32.0f + center.x;
					origin.y = center.y;
				}
				else
					origin = center;
				point2f points[4];
				for (long vertex = 0; vertex < 4; ++vertex)
				{
					bool top = vertex == 0 || vertex == 1;
					bool right = vertex == 1 || vertex == 2;
					points[vertex] = origin;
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
					points[vertex].x += width * dx;
					points[vertex].y += height * dy;
				}
				g_interface_draw_inputs.marker_color = *(color3f const *)&list->items[index].a;
				g_interface_draw_inputs.secondary_marker_color = *(point3f const *)&list->items[index].b;
				g_interface_draw_inputs.value18 = 0.0f;
				g_interface_draw_inputs.marker_opacity = g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user] * list->alpha * alpha;
				g_interface_draw_inputs.icon_timer_fraction = list->items[index].r;
				g_interface_draw_inputs.widget_blue = 1.0f;
				new_hud_set_colored_player(list->items[index].index);
				interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
					kind->bitmap_index, bitmap_index, kind->shader_index);
				++drawn;
			}
		}
	}
	return count;
}

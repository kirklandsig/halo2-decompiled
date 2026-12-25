// @flags /O1 /Oi /Gr /arch:SSE
// A HUD marker can frame one or two icons above its pointer. The frame leaves a gap
// for the pointer in the middle of its bottom edge.

#include "base_definitions.h"
#include "hud_marker_icons.h"
#include "globals.h"
#include "view_context_storage.h"
#include "hud_marker_border.h"
#include "interface_bitmap_quad.h"

// The b1 flag requests a border and b0 keeps it from fading. Only onscreen markers get a border.
// The pointer height supplies the vertical offset. The icon area is 32 scaled pixels wide for
// one icon and 64 for more. One pixel of padding separates it from the two-pixel border.
// @retail 0x24f0fc
void hud_marker_draw_border(s_marker_list const *list, s_hud_marker_icon_placement const *placement, real offset, long count)
{
	if (!g_hud_tag_settings || list->label_index < 0 || list->label_index >= ((s_hud_marker_definitions *)g_hud_tag_settings)->label_count || !list->b1)
		return;
	s_hud_marker_label_definition const *kind = &((s_hud_marker_definitions *)g_hud_tag_settings)->labels[list->label_index];
	if (kind->bitmap_index == NONE || kind->shader_index == NONE || kind->border_bitmap == NONE ||
		placement->hidden || count == 0)
		return;
	point2f center;
	center.x = placement->position.x;
	center.y = placement->position.y;
	center.y -= placement->scale * 16.0f + offset + 1.0f;
	real right_width = count > 1 ? 32.0f : 16.0f;
	real left_width = count > 1 ? 32.0f : 16.0f;
	box2f rect;
	rect.x0 = center.x - (placement->scale * left_width + 1.0f);
	rect.x1 = center.x + (placement->scale * right_width + 1.0f);
	rect.y0 = center.y - (placement->scale * 16.0f + 1.0f);
	rect.y1 = center.y + (placement->scale * 16.0f + 1.0f);
	g_interface_draw_inputs.marker_color = *(color3f const *)&list->primary_color;
	g_interface_draw_inputs.secondary_marker_color = *(point3f const *)&list->secondary_color;
	g_interface_draw_inputs.value18 = 0.0f;
	g_interface_draw_inputs.marker_fill_fraction = list->fill_fraction;
	// The repeated test of hidden matches the original's code.
	if (list->b0)
		g_interface_draw_inputs.marker_opacity = g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user] * list->alpha;
	else if (placement->hidden)
		g_interface_draw_inputs.marker_opacity = 0.0f;
	else
		g_interface_draw_inputs.marker_opacity = (1.0f - placement->fade) * g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user] * list->alpha;
	// The top half of the bitmap supplies all four corners. The bottom half supplies the edges.
	box2f bounds;
	bounds.x0 = 0.0f;
	bounds.x1 = 1.0f;
	bounds.y0 = 0.0f;
	bounds.y1 = 0.5f;
	point2f points[4];
	for (long corner = 0; corner < 4; ++corner)
	{
		bool upper = corner < 2;
		bool right_side = corner == 1 || corner == 2;
		real x = right_side ? rect.x1 : rect.x0;
		real y = upper ? rect.y0 : rect.y1;
		real outer_y = upper ? -2.0f : 2.0f;
		points[0].x = x + (right_side ? 2.0f : -2.0f);
		points[0].y = y + outer_y;
		points[1].y = y + (upper ? -2.0f : 2.0f);
		points[1].x = x;
		points[2].x = x;
		points[2].y = y;
		points[3].x = x + (right_side ? 2.0f : -2.0f);
		points[3].y = y;
		interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
			kind->border_bitmap, 0, kind->shader_index);
	}
	bounds.x0 = 0.0f;
	bounds.x1 = 1.0f;
	bounds.y0 = 0.5f;
	bounds.y1 = 1.0f;
	points[0].x = rect.x0;
	points[0].y = rect.y0 - 2.0f;
	points[1].x = rect.x1;
	points[1].y = rect.y0 - 2.0f;
	points[2].x = rect.x1;
	points[2].y = rect.y0;
	points[3].x = rect.x0;
	points[3].y = rect.y0;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		kind->border_bitmap, 0, kind->shader_index);
	points[0].x = rect.x1;
	points[0].y = rect.y0;
	points[1].x = rect.x1 + 2.0f;
	points[1].y = rect.y0;
	points[2].x = rect.x1 + 2.0f;
	points[2].y = rect.y1;
	points[3].x = rect.x1;
	points[3].y = rect.y1;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		kind->border_bitmap, 0, kind->shader_index);
	points[0].x = rect.x0;
	points[0].y = rect.y0;
	points[1].x = rect.x0 - 2.0f;
	points[1].y = rect.y0;
	points[2].x = rect.x0 - 2.0f;
	points[2].y = rect.y1;
	points[3].x = rect.x0;
	points[3].y = rect.y1;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		kind->border_bitmap, 0, kind->shader_index);
	points[0].x = rect.x0;
	real edge = rect.y1 + 2.0f;
	real split = center.x - placement->scale * 16.0f + 1.0f;
	points[0].y = edge;
	points[1].x = split;
	points[1].y = edge;
	points[2].x = split;
	points[2].y = rect.y1;
	points[3].x = rect.x0;
	points[3].y = rect.y1;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		kind->border_bitmap, 0, kind->shader_index);
	split = placement->scale * 16.0f + center.x;
	points[0].x = rect.x1;
	points[0].y = edge;
	points[1].x = split;
	points[1].y = edge;
	points[2].x = split;
	points[2].y = rect.y1;
	points[3].x = rect.x1;
	points[3].y = rect.y1;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		kind->border_bitmap, 0, kind->shader_index);
}

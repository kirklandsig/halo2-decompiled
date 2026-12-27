// @flags /O1 /Oi /Gr /arch:SSE
// A HUD marker can frame one or two icons above its pointer. The frame leaves a gap
// for the pointer in the middle of its bottom edge.

#include "base_definitions.h"
#include "hud_marker_icons.h"
#include "globals.h"
#include "view_context_storage.h"
#include "hud_marker_border.h"
#include "interface_bitmap_quad.h"

/* The frame is this thick and this far away from the icons, in pixels. */
#define k_marker_border_thickness 2.0f
#define k_marker_border_padding 1.0f

enum { k_border_first_bitmap_index = 0 };

// Draws a frame around the icons of an onscreen marker that requests one.
// The pointer height sets its bottom edge, and the number of eligible icons sets its width
// even if an icon's bitmap could not be drawn.
// @retail 0x24f0fc
void hud_marker_draw_border(s_marker_list const *list, s_hud_marker_icon_placement const *placement,
	real pointer_height, long icon_count)
{
	if (!g_hud_tag_settings || list->label_index < 0 || list->label_index >= g_hud_tag_settings->label_count ||
		!list->has_border)
		return;
	s_hud_marker_label_definition const *kind = &g_hud_tag_settings->labels[list->label_index];
	if (kind->bitmap_index == NONE || kind->shader_index == NONE || kind->border_bitmap == NONE ||
		placement->is_at_edge || icon_count == 0)
		return;

	/* The area of the icons, with the padding around it. */
	point2f center;
	center.x = placement->position.x;
	center.y = placement->position.y;
	center.y -= placement->scale * k_marker_icon_half_size + pointer_height + k_marker_border_padding;
	real right_width = icon_count > 1 ? k_marker_icon_size : k_marker_icon_half_size;
	real left_width = icon_count > 1 ? k_marker_icon_size : k_marker_icon_half_size;
	box2f rect;
	rect.x0 = center.x - (placement->scale * left_width + k_marker_border_padding);
	rect.x1 = center.x + (placement->scale * right_width + k_marker_border_padding);
	rect.y0 = center.y - (placement->scale * k_marker_icon_half_size + k_marker_border_padding);
	rect.y1 = center.y + (placement->scale * k_marker_icon_half_size + k_marker_border_padding);

	g_interface_draw_inputs.marker_color = list->primary_color.rgb;
	// The shader takes red, green and blue as the coordinates of one point.
	g_interface_draw_inputs.secondary_marker_color = *(point3f const *)&list->secondary_color.rgb;
	g_interface_draw_inputs.marker_input = 0.0f;
	g_interface_draw_inputs.marker_fill_fraction = list->fill_fraction;
	// The repeated test of is_at_edge matches the original's code.
	if (list->never_fades)
		g_interface_draw_inputs.marker_opacity =
			g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user] * list->alpha;
	else if (placement->is_at_edge)
		g_interface_draw_inputs.marker_opacity = 0.0f;
	else
		g_interface_draw_inputs.marker_opacity =
			(1.0f - placement->fade) *
			g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user] * list->alpha;

	// The top half of the bitmap supplies all four corners. The bottom half supplies the edges.
	box2f bounds;
	bounds.x0 = 0.0f;
	bounds.x1 = 1.0f;
	bounds.y0 = 0.0f;
	bounds.y1 = 0.5f;
	point2f points[k_quad_corner_count];
	for (long corner = 0; corner < k_quad_corner_count; ++corner)
	{
		bool upper = corner < _quad_bottom_right;
		bool right_side = corner == _quad_top_right || corner == _quad_bottom_right;
		real x = right_side ? rect.x1 : rect.x0;
		real y = upper ? rect.y0 : rect.y1;
		real outer_y = upper ? -k_marker_border_thickness : k_marker_border_thickness;
		points[_quad_top_left].x = x + (right_side ? k_marker_border_thickness : -k_marker_border_thickness);
		points[_quad_top_left].y = y + outer_y;
		points[_quad_top_right].y = y + (upper ? -k_marker_border_thickness : k_marker_border_thickness);
		points[_quad_top_right].x = x;
		points[_quad_bottom_right].x = x;
		points[_quad_bottom_right].y = y;
		points[_quad_bottom_left].x = x + (right_side ? k_marker_border_thickness : -k_marker_border_thickness);
		points[_quad_bottom_left].y = y;
		// The corner names follow the bitmap. Its four screen points can be reflected.
		interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
			kind->border_bitmap, k_border_first_bitmap_index, kind->shader_index);
	}

	/* The top edge. */
	bounds.x0 = 0.0f;
	bounds.x1 = 1.0f;
	bounds.y0 = 0.5f;
	bounds.y1 = 1.0f;
	points[_quad_top_left].x = rect.x0;
	points[_quad_top_left].y = rect.y0 - k_marker_border_thickness;
	points[_quad_top_right].x = rect.x1;
	points[_quad_top_right].y = rect.y0 - k_marker_border_thickness;
	points[_quad_bottom_right].x = rect.x1;
	points[_quad_bottom_right].y = rect.y0;
	points[_quad_bottom_left].x = rect.x0;
	points[_quad_bottom_left].y = rect.y0;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		kind->border_bitmap, k_border_first_bitmap_index, kind->shader_index);

	/* The right edge. */
	points[_quad_top_left].x = rect.x1;
	points[_quad_top_left].y = rect.y0;
	points[_quad_top_right].x = rect.x1 + k_marker_border_thickness;
	points[_quad_top_right].y = rect.y0;
	points[_quad_bottom_right].x = rect.x1 + k_marker_border_thickness;
	points[_quad_bottom_right].y = rect.y1;
	points[_quad_bottom_left].x = rect.x1;
	points[_quad_bottom_left].y = rect.y1;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		kind->border_bitmap, k_border_first_bitmap_index, kind->shader_index);

	/* The left edge. */
	points[_quad_top_left].x = rect.x0;
	points[_quad_top_left].y = rect.y0;
	points[_quad_top_right].x = rect.x0 - k_marker_border_thickness;
	points[_quad_top_right].y = rect.y0;
	points[_quad_bottom_right].x = rect.x0 - k_marker_border_thickness;
	points[_quad_bottom_right].y = rect.y1;
	points[_quad_bottom_left].x = rect.x0;
	points[_quad_bottom_left].y = rect.y1;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		kind->border_bitmap, k_border_first_bitmap_index, kind->shader_index);

	/* The bottom edge leaves a gap one scaled icon wide, less one pixel on the left. */
	points[_quad_top_left].x = rect.x0;
	real edge = rect.y1 + k_marker_border_thickness;
	real split = center.x - placement->scale * k_marker_icon_half_size + 1.0f;
	points[_quad_top_left].y = edge;
	points[_quad_top_right].x = split;
	points[_quad_top_right].y = edge;
	points[_quad_bottom_right].x = split;
	points[_quad_bottom_right].y = rect.y1;
	points[_quad_bottom_left].x = rect.x0;
	points[_quad_bottom_left].y = rect.y1;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		kind->border_bitmap, k_border_first_bitmap_index, kind->shader_index);
	split = placement->scale * k_marker_icon_half_size + center.x;
	points[_quad_top_left].x = rect.x1;
	points[_quad_top_left].y = edge;
	points[_quad_top_right].x = split;
	points[_quad_top_right].y = edge;
	points[_quad_bottom_right].x = split;
	points[_quad_bottom_right].y = rect.y1;
	points[_quad_bottom_left].x = rect.x1;
	points[_quad_bottom_left].y = rect.y1;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		kind->border_bitmap, k_border_first_bitmap_index, kind->shader_index);
}

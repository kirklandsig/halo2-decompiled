// @flags /O1 /Oi /Gr /arch:SSE
// A HUD marker can frame one or two icons above its pointer. The frame leaves a gap
// for the pointer in the middle of its bottom edge.

#include "base_definitions.h"
#include "hud_marker_icons.h"
#include "globals.h"
#include "view_context_storage.h"
#include "hud_marker_border.h"
#include "interface_bitmap_quad.h"

/* The frame is this thick, in pixels. k_marker_border_padding is its distance from the icons. */
#define k_marker_border_thickness 2.0f

enum { k_border_first_bitmap_index = 0 };

// Draws a frame around the icons of an onscreen marker that requests one.
// The pointer height sets its bottom edge, and the number of eligible icons sets its width
// even if an icon's bitmap could not be drawn.
// @retail 0x24f0fc
void hud_marker_draw_border(s_hud_marker const *marker, s_hud_marker_placement const *placement,
	real pointer_height, long icon_count)
{
	if (!g_hud_tag_settings || marker->label_index < 0 || marker->label_index >= g_hud_tag_settings->label_count ||
		!marker->has_border)
		return;
	s_hud_marker_label_definition const *label = &g_hud_tag_settings->labels[marker->label_index];
	if (label->bitmap_index == NONE || label->shader_index == NONE || label->border_bitmap == NONE ||
		placement->is_at_edge || icon_count == 0)
		return;

	/* The area of the icons, with the padding around it. The frame lies just outside. */
	point2f center;
	center.x = placement->position.x;
	center.y = placement->position.y;
	center.y -= placement->scale * k_marker_icon_half_size + pointer_height + k_marker_border_padding;
	real right_width = icon_count > 1 ? k_marker_icon_size : k_marker_icon_half_size;
	real left_width = icon_count > 1 ? k_marker_icon_size : k_marker_icon_half_size;
	box2f icon_area;
	icon_area.x0 = center.x - (placement->scale * left_width + k_marker_border_padding);
	icon_area.x1 = center.x + (placement->scale * right_width + k_marker_border_padding);
	icon_area.y0 = center.y - (placement->scale * k_marker_icon_half_size + k_marker_border_padding);
	icon_area.y1 = center.y + (placement->scale * k_marker_icon_half_size + k_marker_border_padding);

	g_interface_draw_inputs.marker_color = marker->primary_color.rgb;
	g_interface_draw_inputs.secondary_marker_color = marker->secondary_color.rgb;
	g_interface_draw_inputs.marker_input = 0.0f;
	g_interface_draw_inputs.marker_fill_fraction = marker->fill_fraction;
	// The repeated test of is_at_edge matches the original's code.
	if (marker->never_fades)
		g_interface_draw_inputs.marker_opacity =
			g_interface_draw_inputs.hud_opacity[g_render_view_storage.view_context.local_user] * marker->alpha;
	else if (placement->is_at_edge)
		g_interface_draw_inputs.marker_opacity = 0.0f;
	else
		g_interface_draw_inputs.marker_opacity =
			(1.0f - placement->fade) *
			g_interface_draw_inputs.hud_opacity[g_render_view_storage.view_context.local_user] * marker->alpha;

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
		real x = right_side ? icon_area.x1 : icon_area.x0;
		real y = upper ? icon_area.y0 : icon_area.y1;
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
			label->border_bitmap, k_border_first_bitmap_index, label->shader_index);
	}

	/* The top edge. */
	bounds.x0 = 0.0f;
	bounds.x1 = 1.0f;
	bounds.y0 = 0.5f;
	bounds.y1 = 1.0f;
	points[_quad_top_left].x = icon_area.x0;
	points[_quad_top_left].y = icon_area.y0 - k_marker_border_thickness;
	points[_quad_top_right].x = icon_area.x1;
	points[_quad_top_right].y = icon_area.y0 - k_marker_border_thickness;
	points[_quad_bottom_right].x = icon_area.x1;
	points[_quad_bottom_right].y = icon_area.y0;
	points[_quad_bottom_left].x = icon_area.x0;
	points[_quad_bottom_left].y = icon_area.y0;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		label->border_bitmap, k_border_first_bitmap_index, label->shader_index);

	/* The right edge. */
	points[_quad_top_left].x = icon_area.x1;
	points[_quad_top_left].y = icon_area.y0;
	points[_quad_top_right].x = icon_area.x1 + k_marker_border_thickness;
	points[_quad_top_right].y = icon_area.y0;
	points[_quad_bottom_right].x = icon_area.x1 + k_marker_border_thickness;
	points[_quad_bottom_right].y = icon_area.y1;
	points[_quad_bottom_left].x = icon_area.x1;
	points[_quad_bottom_left].y = icon_area.y1;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		label->border_bitmap, k_border_first_bitmap_index, label->shader_index);

	/* The left edge. */
	points[_quad_top_left].x = icon_area.x0;
	points[_quad_top_left].y = icon_area.y0;
	points[_quad_top_right].x = icon_area.x0 - k_marker_border_thickness;
	points[_quad_top_right].y = icon_area.y0;
	points[_quad_bottom_right].x = icon_area.x0 - k_marker_border_thickness;
	points[_quad_bottom_right].y = icon_area.y1;
	points[_quad_bottom_left].x = icon_area.x0;
	points[_quad_bottom_left].y = icon_area.y1;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		label->border_bitmap, k_border_first_bitmap_index, label->shader_index);

	/* The bottom edge leaves a gap one scaled icon wide, less one pixel on the left. */
	points[_quad_top_left].x = icon_area.x0;
	real frame_bottom = icon_area.y1 + k_marker_border_thickness;
	real gap_x = center.x - placement->scale * k_marker_icon_half_size + 1.0f;
	points[_quad_top_left].y = frame_bottom;
	points[_quad_top_right].x = gap_x;
	points[_quad_top_right].y = frame_bottom;
	points[_quad_bottom_right].x = gap_x;
	points[_quad_bottom_right].y = icon_area.y1;
	points[_quad_bottom_left].x = icon_area.x0;
	points[_quad_bottom_left].y = icon_area.y1;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		label->border_bitmap, k_border_first_bitmap_index, label->shader_index);
	gap_x = placement->scale * k_marker_icon_half_size + center.x;
	points[_quad_top_left].x = icon_area.x1;
	points[_quad_top_left].y = frame_bottom;
	points[_quad_top_right].x = gap_x;
	points[_quad_top_right].y = frame_bottom;
	points[_quad_bottom_right].x = gap_x;
	points[_quad_bottom_right].y = icon_area.y1;
	points[_quad_bottom_left].x = icon_area.x1;
	points[_quad_bottom_left].y = icon_area.y1;
	interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)&bounds,
		label->border_bitmap, k_border_first_bitmap_index, label->shader_index);
}

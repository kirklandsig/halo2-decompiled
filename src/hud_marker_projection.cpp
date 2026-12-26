// @flags /O1 /Oi /Gr /arch:SSE
/* Places HUD markers over their targets. Offscreen markers start on an ellipse around the view center.
   Only pointers marked never_fades stay visible there. A blocked line of sight can change an onscreen icon. */

#include "collision_flags.h"
#include "base_definitions.h"
#include "globals.h"
#include "hud_marker_icons.h"
#include "camera_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
#include "actor_shared_records.h"
#include "player_queries.h"
#include <math.h>
#include "real_math_types.h"
#include "matrix_products.h"
#include "render_light_setup.h"
#include "view_projection_and_weather.h"
#include "hud_marker_occlusion_check.h"
#include "local_player_lookup.h"
#include "object_queries.h"
#include "collision_queries.h"
#include "hud_marker_pointer.h"
#include "hud_marker_border.h"
#include "vector_magnitudes.h"

/* Returns the root object to ignore in the sight test, or NONE if the viewer has no unit.
   A vehicle carrying the viewer can be the root. */
static __forceinline long marker_viewer_root(void)
{
	long unit_index;

	if (local_player_is_active(g_render_view_storage.view_context.local_user))
	{
		long player_index = player_get_index(g_render_view_storage.view_context.local_user);
		unit_index =
			((s_player_datum *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_player_datum)))->unit_index;
	}
	else
		unit_index = NONE;
	if (unit_index != NONE)
		unit_index = object_get_root(unit_index);
	return unit_index;
}

/* A marker's extra lift above its base height is at most this part of the distance from the camera. */
#define k_marker_maximum_lift_fraction 0.35

/* A marker shrinks with the distance from the camera, from 24 to 16 pixels of 32 over the first ten world units.
   The steps are whole pixels. */
#define k_marker_near_pixels 24.0f
#define k_marker_far_pixels 16.0f
#define k_marker_scale_per_pixel 0.03125f
#define k_marker_scale_per_world_unit 0.1f

// Draws a marker: its pointer, and above it its icons and their border.
// @retail 0x24e59f
void __stdcall hud_marker_draw_list(s_marker_list *list)
{
	/* This view reserves all of s_collision_test_result. The marker needs only the trace's return value. */
	struct s_marker_collision_result
	{
		byte unknown00[8];
		point3f point;
		byte unknown14[0x24 - 0x14];
		short material_type;
		byte unknown26[0x4c - 0x26];
		long surface_references[3];
		byte surface_flags[2];
		short bsp_material_index;
	};

	/* The point in the world, lifted above the target. */
	point3f const *position = &list->position;
	real distance = distance3d(position, &g_render_view_storage.camera.position);
	real lift = list->maximum_lift;
	if (lift > distance * k_marker_maximum_lift_fraction)
		lift = (real)(distance * k_marker_maximum_lift_fraction);

	vector3f const *up = g_real_math_up3d;
	real height = list->base_height + lift;
	point3f point;
	point.x = up->i * height + position->x;
	point.y = up->j * height + position->y;
	point.z = up->k * height + position->z;

	s_hud_marker_icon_placement placement;
	placement.size = 0.0f;
	placement.is_at_edge = false;
	placement.is_offscreen = 0;
	// As in the original, icons and borders never fade here. The pointer still tests the screen edge.
	placement.fading = false;
	placement.is_blocked = false;
	placement.camera_distance = distance;
	placement.fade = 0.0f;

	/* The point on the screen, as an offset from the center of the view in halves of its size. */
	point3f transformed;
	transform4x3f_apply_point((transform4x3f const *)&g_render_view_storage.projection.camera, &point, &transformed);
	vector3f_normalize_get_length((vector3f *)&transformed);

	point2f offset;
	point2f normalized;
	bool projected_inside_view = true;
	if (render_project_point_to_screen(&g_render_view_storage.projection.camera, 0, (vector3f const *)&transformed,
		&offset, (s_view const *)&g_render_view_storage.camera))
	{
		normalized.x =
			offset.x - (real)(g_render_view_storage.camera.left +
				(g_render_view_storage.camera.right - g_render_view_storage.camera.left) / 2);
		normalized.y =
			offset.y - (real)(g_render_view_storage.camera.top +
				(g_render_view_storage.camera.bottom - g_render_view_storage.camera.top) / 2);
		normalized.x /= (real)((g_render_view_storage.camera.right - g_render_view_storage.camera.left) / 2);
		normalized.y /= (real)((g_render_view_storage.camera.bottom - g_render_view_storage.camera.top) / 2);
	}
	else
	{
		// When projection fails, the camera axes still give the direction to the edge.
		normalized.x = transformed.x;
		normalized.y = 0.0f - transformed.y;
		projected_inside_view = false;
	}

	/* The edge ellipse takes its two radii from the camera's safe area. */
	real half_width = (real)(g_render_view_storage.camera.safe_area.right - g_render_view_storage.camera.safe_area.left) * 0.5f;
	real half_height =
		(real)(g_render_view_storage.camera.safe_area.bottom - g_render_view_storage.camera.safe_area.top) * 0.5f;
	real half_extent_product = half_height * half_width;
	real ex = half_height * normalized.x;
	real ey = half_width * normalized.y;

	// The ellipse test uses normalized offsets but radii in pixels. A failed projection
	// always takes this path, which scales the direction out to the ellipse.
	if (!projected_inside_view || half_extent_product * half_extent_product <= ey * ey + ex * ex)
	{
		placement.size = 1.0f;
		placement.is_at_edge = true;
		placement.is_offscreen = 1;
		real scale = (real)sqrt((double)(half_extent_product * half_extent_product) / (ey * ey + ex * ex));
		offset.x = scale * normalized.x;
		offset.y = scale * normalized.y;
		placement.forward_i = offset.x;
		placement.forward_j = offset.y;
		normalize2d((point2f *)&placement.forward_i);
	}
	else
	{
		placement.forward_i = 0.0f;
		placement.forward_j = 1.0f;
		offset.x = (real)((g_render_view_storage.camera.right - g_render_view_storage.camera.left) / 2) * normalized.x;
		offset.y = (real)((g_render_view_storage.camera.bottom - g_render_view_storage.camera.top) / 2) * normalized.y;
		if (hud_marker_has_occlusion_variant(list))
		{
			s_marker_collision_result collision;
			collision.material_type = NONE;
			long viewer_root_index = marker_viewer_root();
			if (collision_trace_between_points(k_collision_sight_line_mask, &g_render_view_storage.camera.position,
				&point, viewer_root_index, list->ignored_object_index, (s_collision_test_result *)&collision))
				placement.is_blocked = true;
		}
	}

	/* The point in pixels of the screen, and the size there. */
	offset.x += (real)((g_render_view_storage.camera.right - g_render_view_storage.camera.left) / 2);
	offset.y += (real)((g_render_view_storage.camera.bottom - g_render_view_storage.camera.top) / 2);
	placement.position = offset;
	placement.position.x = (real)g_render_view_storage.camera.left + placement.position.x;
	placement.position.y = (real)g_render_view_storage.camera.top + placement.position.y;

	real far_fraction = placement.camera_distance * k_marker_scale_per_world_unit;
	if (0.0f > far_fraction)
		far_fraction = 0.0f;
	else if (far_fraction > 1.0f)
		far_fraction = 1.0f;
	placement.scale =
		(real)real_floor((1.0f - far_fraction) * k_marker_near_pixels + far_fraction * k_marker_far_pixels + 0.5f);
	placement.scale *= k_marker_scale_per_pixel;
	placement.position.y -= list->screen_height_offset;

	/* The height of the pointer sets the offset for the icons and their border. */
	real pointer_height = hud_marker_draw_pointer((s_hud_marker_pointer_view const *)list, &placement);
	long count = hud_marker_draw_icons(list, &placement, pointer_height);
	hud_marker_draw_border(list, &placement, pointer_height, count);
}

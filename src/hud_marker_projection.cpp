// @flags /O1 /Oi /Gr /arch:SSE
/* Places HUD markers over their targets. Offscreen targets get a pointer on an ellipse
   around the view center. A blocked line of sight can change an onscreen icon. */

#include "base_definitions.h"
#include "globals.h"
#include "hud_marker_icons.h"
#include "camera_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
#include "actor_shared_records.h"
#include "player_queries.h"
#include <math.h>

struct s_view;
struct s_hud_marker_pointer_view;
struct s_hud_marker_pointer_placement;

real distance3d(point3f const *a, point3f const *b);
point3f *transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *out);
real vector3f_normalize_get_length(vector3f *v);
bool render_project_point_to_screen(s_camera const *camera, short_rectangle2d const *rect, vector3f const *v, point2f *out, s_view const *view);
real normalize2d(point2f *v);
double __cdecl real_floor(real value);
bool hud_marker_has_occlusion_variant(s_marker_list const *list);
bool local_player_is_active(long local_player_index);
long player_get_index(long local_player_index);
long object_get_root(long object_index);
bool collision_trace_between_points(long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long ignore_unit_index, s_collision_test_result *result);
real hud_marker_draw_pointer(s_hud_marker_pointer_view const *marker, s_hud_marker_pointer_placement const *placement);
long __stdcall hud_marker_draw_icons(s_marker_list const *list, s_hud_marker_icon_placement const *placement, real offset);
void hud_marker_draw_border(s_marker_list const *list, s_hud_marker_icon_placement const *placement, real offset, long count);

/* Returns the root object to ignore in the sight test, or NONE if the viewer has no unit.
   A vehicle carrying the viewer can be the root. */
static __forceinline long marker_viewer_unit(void)
{
	long unit_index;

	if (local_player_is_active(g_render_view_storage.view_context.local_user))
	{
		long player_index = player_get_index(g_render_view_storage.view_context.local_user);
		unit_index = ((s_player_datum *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_player_datum)))->unit_index;
	}
	else
		unit_index = NONE;
	if (unit_index != NONE)
		unit_index = object_get_root(unit_index);
	return unit_index;
}

// Extra lift above the target is limited to 35 percent of the distance from the camera.
// The pointer sets the offset for the icons and their border.
// @retail 0x24e59f
void __stdcall hud_marker_draw_list(s_marker_list *list)
{
	struct s_marker_collision_result
	{
		byte unknown00[8];
		point3f point;
		byte unknown14[0x24 - 0x14];
		short material_type;
		byte unknown26[0x4c - 0x26];
		long surface_references[3];
		byte surface_flags[2];
		short surface_index;
	};
	point3f const *position = &list->position;
	real distance = distance3d(position, &g_render_view_storage.camera.position);
	real lift = list->maximum_lift;
	if (lift > distance * 0.35)
		lift = (real)(distance * 0.35);

	vector3f const *up = g_real_math_up3d;
	real height = list->base_height + lift;
	point3f point;
	point.x = up->i * height + position->x;
	point.y = up->j * height + position->y;
	point.z = up->k * height + position->z;

	s_hud_marker_icon_placement placement;
	placement.size = 0.0f;
	placement.hidden = false;
	placement.is_offscreen = 0;
	placement.fading = false;
	placement.alternate = false;
	placement.camera_distance = distance;
	placement.fade = 0.0f;

	point3f transformed;
	transform4x3f_apply_point((transform4x3f const *)&g_render_view_storage.projection.camera, &point, &transformed);
	vector3f_normalize_get_length((vector3f *)&transformed);

	point2f offset;
	point2f normalized;
	bool on_screen = true;
	if (render_project_point_to_screen(&g_render_view_storage.projection.camera, 0, (vector3f const *)&transformed, &offset, (s_view const *)&g_render_view_storage.camera))
	{
		normalized.x = offset.x - (real)(g_render_view_storage.camera.left + (g_render_view_storage.camera.right - g_render_view_storage.camera.left) / 2);
		normalized.y = offset.y - (real)(g_render_view_storage.camera.top + (g_render_view_storage.camera.bottom - g_render_view_storage.camera.top) / 2);
		normalized.x /= (real)((g_render_view_storage.camera.right - g_render_view_storage.camera.left) / 2);
		normalized.y /= (real)((g_render_view_storage.camera.bottom - g_render_view_storage.camera.top) / 2);
	}
	else
	{
		// When projection fails, the camera axes still give the direction to the edge.
		normalized.x = transformed.x;
		normalized.y = 0.0f - transformed.y;
		on_screen = false;
	}

	real half_width = (real)(g_render_view_storage.camera.outer.right - g_render_view_storage.camera.outer.left) * 0.5f;
	real half_height = (real)(g_render_view_storage.camera.outer.bottom - g_render_view_storage.camera.outer.top) * 0.5f;
	real half_extents = half_height * half_width;
	real ex = half_height * normalized.x;
	real ey = half_width * normalized.y;

	// The original compares normalized offsets with the outer rectangle's half sizes in pixels.
	// A failed projection always takes the edge placement path.
	if (!on_screen || half_extents * half_extents <= ey * ey + ex * ex)
	{
		placement.size = 1.0f;
		placement.hidden = true;
		placement.is_offscreen = 1;
		real scale = (real)sqrt((double)(half_extents * half_extents) / (ey * ey + ex * ex));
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
			long unit_index = marker_viewer_unit();
			if (collision_trace_between_points(0x16808c2d, &g_render_view_storage.camera.position, &point, unit_index, list->ignored_object_index, (s_collision_test_result *)&collision))
				placement.alternate = true;
		}
	}

	offset.x += (real)((g_render_view_storage.camera.right - g_render_view_storage.camera.left) / 2);
	offset.y += (real)((g_render_view_storage.camera.bottom - g_render_view_storage.camera.top) / 2);
	placement.position = offset;
	placement.position.x = (real)g_render_view_storage.camera.left + placement.position.x;
	placement.position.y = (real)g_render_view_storage.camera.top + placement.position.y;

	// Over the first ten world units the scale drops from 24/32 to 16/32 in steps of 1/32.
	real t = placement.camera_distance * 0.1f;
	if (0.0f > t)
		t = 0.0f;
	else if (t > 1.0f)
		t = 1.0f;
	placement.scale = (real)real_floor((1.0f - t) * 24.0f + t * 16.0f + 0.5f);
	placement.scale *= 0.03125f;
	placement.position.y -= list->screen_height_offset;

	real marker_offset = hud_marker_draw_pointer((s_hud_marker_pointer_view const *)list, (s_hud_marker_pointer_placement const *)&placement);
	long count = hud_marker_draw_icons(list, &placement, marker_offset);
	hud_marker_draw_border(list, &placement, marker_offset, count);
}

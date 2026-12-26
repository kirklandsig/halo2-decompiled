// @flags /O1 /Oi /arch:SSE /Gr
/* Finds the screen points that hud widgets are placed from: the corners of the view, its center, or the
   target a weapon locks on to. */

#include "hud_status.h"
#include "hud_widgets.h"
#include "view_context_storage.h"
#include "player_datum.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "camera_storage.h"
#include "render_view_records.h"
#include "globals.h"
#include "new_hud_anchors.h"
#include "hs_game_evaluators.h"
#include "matrix_products.h"
#include "render_light_setup.h"
#include "view_projection_and_weather.h"
#include "local_player_lookup.h"
#include "camera_modes.h"
#include "camera_observer_view.h"

/* An anchor that has no point on the screen lies here, outside every view. */
#define k_anchor_off_screen 10000.0f

// Gives the point on the screen of an anchor (e_hud_anchor). In first person the center lies at the height of
// the point that the camera would look at if its view were not shifted on the screen. An anchor without a name
// follows the target that the primary weapon locks on to, or goes off the screen without one.
// @retail 0x1396c7
void new_hud_get_anchor_position(long anchor, point2f *point)
{
	switch (anchor)
	{
	case _hud_anchor_top_right:
	{
		real y = (real)g_render_view_storage.camera.inner_bounds.top;
		point->x = (real)g_render_view_storage.camera.inner_bounds.right;
		point->y = y;
		break;
	}
	case _hud_anchor_top_left:
	{
		real y = (real)g_render_view_storage.camera.inner_bounds.top;
		point->x = (real)g_render_view_storage.camera.inner_bounds.left;
		point->y = y;
		break;
	}
	case _hud_anchor_bottom_left:
	{
		real y = (real)g_render_view_storage.camera.inner_bounds.bottom;
		point->x = (real)g_render_view_storage.camera.inner_bounds.left;
		point->y = y;
		break;
	}
	case _hud_anchor_bottom_right:
	{
		real y = (real)g_render_view_storage.camera.inner_bounds.bottom;
		point->x = (real)g_render_view_storage.camera.inner_bounds.right;
		point->y = y;
		break;
	}
	case _hud_anchor_center:
	{
		long unit_index;
		if (local_player_is_active(g_render_view_storage.view_context.local_user))
			unit_index = PLAYER_DATUM_AT(player_get_index(g_render_view_storage.view_context.local_user))->unit_index;
		else
			unit_index = NONE;
		point->x = (real)((g_render_view_storage.camera.inner_bounds.left + g_render_view_storage.camera.inner_bounds.right) / 2);
		point->y = (real)((g_render_view_storage.camera.inner_bounds.top + g_render_view_storage.camera.inner_bounds.bottom) / 2);
		if (unit_index != NONE &&
			camera_get_view_type(g_render_view_storage.view_context.local_user) == _camera_view_first_person)
		{
			point3f ahead;
			ahead.x = g_render_view_storage.camera.position.x + g_render_view_storage.camera.forward.i;
			ahead.y = g_render_view_storage.camera.position.y + g_render_view_storage.camera.forward.j;
			ahead.z = g_render_view_storage.camera.position.z + g_render_view_storage.camera.forward.k;
			s_camera_observer_view *view =
				camera_observer_player_get_view_state(g_render_view_storage.view_context.local_user);
			point3f unshifted;
			unshifted.x = (0.0f - view->deviation) * g_render_view_storage.camera.up.i + ahead.x;
			unshifted.y = (0.0f - view->deviation) * g_render_view_storage.camera.up.j + ahead.y;
			real const &height = 0.0f - view->deviation;
			unshifted.z = g_render_view_storage.camera.up.k * height + ahead.z;
			point3f transformed;
			transform4x3f_apply_point((transform4x3f const *)&g_render_view_storage.projection.camera, &unshifted,
				&transformed);
			point2f screen;
			if (render_project_point_to_screen(&g_render_view_storage.projection.camera, 0,
				(vector3f const *)&transformed, &screen, (s_view const *)&g_render_view_storage.camera))
				point->y = screen.y;
		}
		point->x = (real)real_floor(point->x + 0.5f);
		point->y = (real)real_floor(point->y + 0.5f);
		break;
	}
	default:
	{
		s_hud_player_status *status = ((s_new_hud_globals *)g_new_hud_state)->current_status;
		if (status->primary_weapon.is_locking_on || status->primary_weapon.has_target_lock)
		{
			point3f transformed;
			transform4x3f_apply_point((transform4x3f const *)&g_render_view_storage.projection.camera,
				&status->primary_weapon.target_position, &transformed);
			vector3f_normalize_get_length((vector3f *)&transformed);
			point2f screen;
			if (render_project_point_to_screen(&g_render_view_storage.projection.camera, 0,
				(vector3f const *)&transformed, &screen, (s_view const *)&g_render_view_storage.camera))
			{
				point->x = (real)real_floor(screen.x + 0.5f);
				point->y = (real)real_floor(screen.y + 0.5f);
				break;
			}
		}
		point->x = k_anchor_off_screen;
		point->y = k_anchor_off_screen;
		break;
	}
	}
}

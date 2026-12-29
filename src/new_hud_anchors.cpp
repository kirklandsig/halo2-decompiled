// @flags /O1 /Oi /arch:SSE /Gr
/* Finds the screen points that hud widgets are placed from: the corners of the safe area
   (the part a TV can show without clipping), the HUD center,
   or the target a weapon locks on to. */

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
#include "vector_magnitudes.h"

/* An anchor that has no point on the screen lies here, outside every view. */
#define k_anchor_off_screen 10000.0f

// Gives the point on the screen of an anchor (e_hud_anchor): a corner of the safe area or its middle.
// In first person the center's height is that of the point one unit ahead of the camera, lowered by the view's
// deviation, which is how far the camera's screen shift moves that point.
// Any value outside e_hud_anchor needs the current hud status. It follows the primary weapon's target during lock
// acquisition or lock, and goes off screen without a target or if the target cannot be projected.
// @retail 0x1396c7
void new_hud_get_anchor_position(long anchor, point2f *point)
{
	switch (anchor)
	{
	case _hud_anchor_top_right:
	{
		real y = (real)g_render_view_storage.camera.safe_area.top;
		point->x = (real)g_render_view_storage.camera.safe_area.right;
		point->y = y;
		break;
	}
	case _hud_anchor_top_left:
	{
		real y = (real)g_render_view_storage.camera.safe_area.top;
		point->x = (real)g_render_view_storage.camera.safe_area.left;
		point->y = y;
		break;
	}
	case _hud_anchor_bottom_left:
	{
		real y = (real)g_render_view_storage.camera.safe_area.bottom;
		point->x = (real)g_render_view_storage.camera.safe_area.left;
		point->y = y;
		break;
	}
	case _hud_anchor_bottom_right:
	{
		real y = (real)g_render_view_storage.camera.safe_area.bottom;
		point->x = (real)g_render_view_storage.camera.safe_area.right;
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
		// If projection fails, the center stays midway between the edges.
		point->x = (real)((g_render_view_storage.camera.safe_area.left + g_render_view_storage.camera.safe_area.right) / 2);
		point->y = (real)((g_render_view_storage.camera.safe_area.top + g_render_view_storage.camera.safe_area.bottom) / 2);
		if (unit_index != NONE &&
			camera_get_view_type(g_render_view_storage.view_context.local_user) == _camera_view_first_person)
		{
			// The camera shift moves the center vertically in first person.
			point3f ahead;
			ahead.x = g_render_view_storage.camera.position.x + g_render_view_storage.camera.forward.i;
			ahead.y = g_render_view_storage.camera.position.y + g_render_view_storage.camera.forward.j;
			ahead.z = g_render_view_storage.camera.position.z + g_render_view_storage.camera.forward.k;
			s_camera_observer_view *view =
				camera_observer_player_get_view_state(g_render_view_storage.view_context.local_user);
			point3f lowered_point;
			lowered_point.x = (0.0f - view->deviation) * g_render_view_storage.camera.up.i + ahead.x;
			lowered_point.y = (0.0f - view->deviation) * g_render_view_storage.camera.up.j + ahead.y;
			real const &height = 0.0f - view->deviation;
			lowered_point.z = g_render_view_storage.camera.up.k * height + ahead.z;
			// projection.camera begins with the world-to-camera transform.
			// render_project_point_to_screen takes the transformed point as a vector from the eye.
			// With null bounds it uses the viewport in the camera storage.
			point3f transformed;
			transform4x3f_apply_point((transform4x3f const *)&g_render_view_storage.projection.camera, &lowered_point,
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
		// The marker follows the target even before the weapon locks.
		s_hud_player_status *status = g_new_hud_state->current_status;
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

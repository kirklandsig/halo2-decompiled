// @flags /O1 /Oi /arch:SSE /Gr
/* Finds the screen points that hud widgets are placed from: the corners of the view, its center, or the
   target a weapon locks on to. */

#include "view_context_storage.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "camera_storage.h"
#include "render_view_records.h"
#include "globals.h"

struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_new_hud_state;

/* the parts of the new hud's game state (g_new_hud_state) read here */
struct s_new_hud_anchor_view
{
	byte unknown000[0x1bc];
	byte *anchor;
};

/* the parts of the hud status record read here: the state of a target lock and the position of the target */
struct s_hud_lock_anchor_view
{
	byte unknown00[0xad];
	bool is_locking_on;
	bool has_target_lock;
	byte unknown0af[0xb4 - 0xaf];
	point3f position;
};

point3f *transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *out);
real vector3f_normalize_get_length(vector3f *v);
bool render_project_point_to_screen(s_camera const *camera, short_rectangle2d const *rect, vector3f const *v, point2f *out, s_view const *view);
double __cdecl real_floor(real value);
bool local_player_is_active(long local_player_index);
long player_get_index(long local_player_index);
long camera_get_view_type(long index);
s_player_state *camera_observer_player_get_view_state(long index);

// Gets the screen point of an anchor. 0 to 3 are the corners: top right, top left, bottom left, bottom right.
// 4 is the center; for a player with a unit in first person, its height is that of a projected point ahead of
// the camera. Any other anchor is the locked target, or a point far off the screen when there is none.
// @retail 0x1396c7
void new_hud_get_anchor_position(long a, point2f *point)
{
	switch (a)
	{
	case 0:
	{
		real y = (real)g_render_view_storage.camera.outer.top;
		point->x = (real)g_render_view_storage.camera.outer.right;
		point->y = y;
		break;
	}
	case 1:
	{
		real y = (real)g_render_view_storage.camera.outer.top;
		point->x = (real)g_render_view_storage.camera.outer.left;
		point->y = y;
		break;
	}
	case 2:
	{
		real y = (real)g_render_view_storage.camera.outer.bottom;
		point->x = (real)g_render_view_storage.camera.outer.left;
		point->y = y;
		break;
	}
	case 3:
	{
		real y = (real)g_render_view_storage.camera.outer.bottom;
		point->x = (real)g_render_view_storage.camera.outer.right;
		point->y = y;
		break;
	}
	case 4:
	{
		long unit_index;
		if (local_player_is_active(g_render_view_storage.view_context.local_user))
			unit_index = *(long *)(g_player_records->data + (player_get_index(g_render_view_storage.view_context.local_user) & 0xffff) * 0x21c + 0x2c);
		else
			unit_index = NONE;
		point->x = (real)((g_render_view_storage.camera.outer.left + g_render_view_storage.camera.outer.right) / 2);
		point->y = (real)((g_render_view_storage.camera.outer.top + g_render_view_storage.camera.outer.bottom) / 2);
		if (unit_index != NONE && !camera_get_view_type(g_render_view_storage.view_context.local_user))
		{
			point3f eye;
			eye.x = g_render_view_storage.camera.position.x + g_render_view_storage.camera.forward.i;
			eye.y = g_render_view_storage.camera.position.y + g_render_view_storage.camera.forward.j;
			eye.z = g_render_view_storage.camera.position.z + g_render_view_storage.camera.forward.k;
			byte *state = (byte *)camera_observer_player_get_view_state(g_render_view_storage.view_context.local_user);
			point3f feet;
			feet.x = (0.0f - *(real *)(state + 0x48)) * g_render_view_storage.camera.up.i + eye.x;
			feet.y = (0.0f - *(real *)(state + 0x48)) * g_render_view_storage.camera.up.j + eye.y;
			real const &height = 0.0f - *(real *)(state + 0x48);
			feet.z = g_render_view_storage.camera.up.k * height + eye.z;
			point3f transformed;
			transform4x3f_apply_point((transform4x3f const *)&g_render_view_storage.projection.camera, &feet, &transformed);
			point2f screen;
			if (render_project_point_to_screen(&g_render_view_storage.projection.camera, 0, (vector3f const *)&transformed, &screen, (s_view const *)&g_render_view_storage.camera))
				point->y = screen.y;
		}
		point->x = (real)real_floor(point->x + 0.5f);
		point->y = (real)real_floor(point->y + 0.5f);
		break;
	}
	default:
	{
		s_hud_lock_anchor_view *anchor = (s_hud_lock_anchor_view *)((s_new_hud_anchor_view *)g_new_hud_state)->anchor;
		if (anchor->is_locking_on || anchor->has_target_lock)
		{
			point3f transformed;
			transform4x3f_apply_point((transform4x3f const *)&g_render_view_storage.projection.camera, &anchor->position, &transformed);
			vector3f_normalize_get_length((vector3f *)&transformed);
			point2f screen;
			if (render_project_point_to_screen(&g_render_view_storage.projection.camera, 0, (vector3f const *)&transformed, &screen, (s_view const *)&g_render_view_storage.camera))
			{
				point->x = (real)real_floor(screen.x + 0.5f);
				point->y = (real)real_floor(screen.y + 0.5f);
				break;
			}
		}
		point->x = 10000.0f;
		point->y = 10000.0f;
		break;
	}
	}
}

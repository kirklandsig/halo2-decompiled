// @flags /O2 /arch:SSE /Gr
/* The reflection of the sky on the water plane: the sky drawn a second time, as a horizontal mirror shows
   it. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "frame_storage.h"
#include "reset_storage.h"
#include <xtl.h>
#include <string.h>

struct s_render_reset_state;
extern long g_render_main_target_index;
extern byte g_render_shader_state_dirty;

void shader_state_reset(s_render_reset_state *state);
void surface_select_with_viewport(short index, short element, bool use_depth);
void render_target_clear_full_screen(void);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
void render_view_set_constants(bool scaled, byte const *camera, real const *projection, long mode);
void sky_model_render(void);

/* The projection block of the frame, which starts with the view transform and its inverse. */
struct s_reflection_projection
{
	transform4x3f transform;
	transform4x3f inverse;
	byte unknown68[0xc0 - 0x68];
};

/* Clears render target 21 to the given color and draws the sky into it with the view reflected in the plane
   z = height. Then the camera, the projection and the render target are set back. */
// @retail 0x3bd00
bool __stdcall render_sky_reflection(real height, dword color)
{
	long target = g_render_main_target_index;
	g_render_shader_state_dirty = true;
	shader_state_reset((s_render_reset_state *)g_reset_storage.data);
	s_reflection_projection saved_projection = *(s_reflection_projection const *)g_frame_storage.projection;
	s_reflection_projection projection = saved_projection;
	s_frame_camera saved_camera = g_frame_storage.camera;
	s_frame_camera camera = saved_camera;
	g_render_main_target_index = 21;
	surface_select_with_viewport(21, 0, false);
	if (g_frame_storage.scaled && !g_render_main_target_index)
		render_target_clear_full_screen();
	D3DDevice_Clear(0, NULL, 0xf0, color, 1.0f, 0);
	/* The view fills the whole target, which is 512 by 256. */
	camera.left = 0;
	camera.right = 512;
	camera.top = 0;
	camera.bottom = 256;
	projection.transform.up.i = 0.0f - projection.transform.up.i;
	projection.transform.up.j = 0.0f - projection.transform.up.j;
	projection.transform.up.k = 0.0f - projection.transform.up.k;
	projection.transform.position.z = height * 2.0f - projection.transform.position.z;
	matrix4x3_invert(&projection.transform, &projection.inverse);
	render_view_set_constants(false, (byte const *)&camera, (real const *)&projection, 21);
	sky_model_render();
	surface_select_with_viewport((short)target, 0, true);
	g_frame_storage.camera = saved_camera;
	memcpy(g_frame_storage.projection, &saved_projection, sizeof(saved_projection));
	g_render_main_target_index = target;
	render_view_set_constants(false, (byte const *)&saved_camera, (real const *)&saved_projection, target);
	return true;
}

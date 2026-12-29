// @flags /O2 /arch:SSE /Gr
// Draws the reflection of the sky for the water. The water's shader reads it from the texture
// _render_target_sky_reflection, which lies in the memory of the shadow map.

#include "base_definitions.h"
#include "real_math_types.h"
#include "frame_storage.h"
#include "shader_input_state.h"
#include <xtl.h>
#include <string.h>
#include "render_sky_reflection.h"
#include "render_mode_pass.h"
#include "render_device.h"
#include "render_filters_and_visibility.h"
#include "matrix4x3.h"
#include "render_lights_shadows_sky.h"

// The reflection pass saves and restores both transforms and the remaining projection parameters together.
struct s_reflection_projection
{
	transform4x3f world_to_camera;
	transform4x3f camera_to_world;
	byte projection_parameters[sizeof(g_frame_storage.projection) - 2 * sizeof(transform4x3f)];
};
CHECK_SIZE(s_reflection_projection, sizeof(g_frame_storage.projection));

// Target dimensions in pixels.
enum
{
	k_sky_reflection_width = 512,
	k_sky_reflection_height = 256,
};

// Draws the sky reflected across the water at height and always returns true, even if no sky draws.
// Clears the reflection texture to the supplied color first. Restores the main view, target and shader
// constants afterward.
// @retail 0x3bd00
bool __stdcall render_sky_reflection(real height, dword color)
{
	long saved_target = g_render_main_target_index;
	g_render_shader_state_dirty = true;
	shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	s_reflection_projection saved_projection = *(s_reflection_projection const *)g_frame_storage.projection;
	s_reflection_projection projection = saved_projection;
	s_frame_camera saved_camera = g_frame_storage.camera;
	s_frame_camera camera = saved_camera;
	g_render_main_target_index = _render_target_sky_reflection;
	surface_select_with_viewport(_render_target_sky_reflection, 0, false);
	// Never true here, as the main target is now the reflection texture. render_target_clear has the same check.
	if (g_frame_storage.scaled && g_render_main_target_index == _render_target_frame_buffer)
		render_target_clear_full_screen();
	D3DDevice_Clear(0, NULL, k_device_clear_color, color, 1.0f, 0);

	// Use the whole reflection texture, even for a split-screen view.
	camera.left = 0;
	camera.right = k_sky_reflection_width;
	camera.top = 0;
	camera.bottom = k_sky_reflection_height;

	// Reverse the world z axis in camera space and reflect the translation's z component about height.
	// That component is the depth of the world origin in camera space, not a height in the world. In general
	// the result is not an exact mirror across the water.
	// The camera position supplied separately to the shader stays at the viewer.
	projection.world_to_camera.up.i = 0.0f - projection.world_to_camera.up.i;
	projection.world_to_camera.up.j = 0.0f - projection.world_to_camera.up.j;
	projection.world_to_camera.up.k = 0.0f - projection.world_to_camera.up.k;
	projection.world_to_camera.position.z = height * 2.0f - projection.world_to_camera.position.z;
	matrix4x3_invert(&projection.world_to_camera, &projection.camera_to_world);
	render_view_set_constants(false, (byte const *)&camera, (real const *)&projection, _render_target_sky_reflection);
	sky_model_render();

	// Restore the main view and set its shader constants without viewport scaling.
	surface_select_with_viewport((short)saved_target, 0, true);
	g_frame_storage.camera = saved_camera;
	memcpy(g_frame_storage.projection, &saved_projection, sizeof(saved_projection));
	g_render_main_target_index = saved_target;
	render_view_set_constants(false, (byte const *)&saved_camera, (real const *)&saved_projection, saved_target);
	return true;
}

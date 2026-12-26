/* The current view keeps its camera, projection and player context together with the flags for the light being
   drawn. */

#ifndef RENDER_VIEW_STORAGE_H
#define RENDER_VIEW_STORAGE_H

#include "layout_checks.h"
#include "camera_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"

/* The flags of the light that is being drawn. They mean something only while is_rendering_light is set. */
enum
{
	_view_light_is_omnidirectional_bit = 0,
	_view_light_has_second_color_bit = 1,
	_view_light_casts_shadow_bit = 2,
	_view_light_filters_shadow_bit = 3,
	/* With this bit and not the next, the shadow is that of a single object, in the small shadow map. */
	_view_light_is_object_shadow_bit = 4,
	_view_light_uses_full_shadow_map_bit = 5,
	/* The shadow map fits a sphere around an object marker (shadow_map_fit_window). */
	_view_light_fits_shadow_map_bit = 6,
};

/* First-person lighting clears bits 2 through 5 with this mask. The fitted shadow map bit is separate. */
#define k_view_light_shadow_flags 0x3cUL

/* The renderer sets up one camera per view. Cropped and offset views, menu scenes and the main menu map
   set uses_detail_override to favor more detailed materials and textures. */
struct s_render_view_storage
{
	s_camera_storage camera;
	s_projection_storage projection;
	s_view_context_storage view_context;
	bool is_interface_scene;  /* a menu scene whose lights run visibility queries without a parent camera query */
	byte unknown_271[3];
	dword flags;  /* current light, while is_rendering_light is set */
	byte is_rendering_light;
	bool uses_detail_override;
	byte unknown_27a[2];
};
CHECK_OFFSET(s_render_view_storage, camera, 0x0);
CHECK_OFFSET(s_render_view_storage, projection, 0x74);
CHECK_OFFSET(s_render_view_storage, view_context, 0x134);
CHECK_OFFSET(s_render_view_storage, is_interface_scene, 0x270);
CHECK_OFFSET(s_render_view_storage, flags, 0x274);
CHECK_OFFSET(s_render_view_storage, is_rendering_light, 0x278);
CHECK_OFFSET(s_render_view_storage, uses_detail_override, 0x279);
CHECK_SIZE(s_render_view_storage, 0x27c);

extern s_render_view_storage g_render_view_storage;

#endif

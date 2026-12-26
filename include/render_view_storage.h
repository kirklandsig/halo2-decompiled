#ifndef RENDER_VIEW_STORAGE_H
#define RENDER_VIEW_STORAGE_H

/* The view that is being drawn: its camera, its projection, what else is known about it, and the flags of
   the light that is being drawn in it. */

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

/* The four flags that tell how the light casts its shadow */
#define k_view_light_shadow_flags 0x3cUL

/* is_interface_scene marks a scene drawn inside the interface. Cropped views, offset views and
   interface scenes set uses_detail_override to favor more detailed materials and textures.
   flags belong to the light that is being drawn. */
struct s_render_view_storage
{
	s_camera_storage camera;
	s_projection_storage projection;
	s_view_context_storage view_context;
	bool is_interface_scene;
	byte unknown_271[3];
	dword flags;
	byte is_rendering_light;
	bool uses_detail_override;
	byte unknown_27a[2];
};

extern s_render_view_storage g_render_view_storage;

CHECK_OFFSET(s_render_view_storage, camera, 0x0);
CHECK_OFFSET(s_render_view_storage, projection, 0x74);
CHECK_OFFSET(s_render_view_storage, view_context, 0x134);
CHECK_OFFSET(s_render_view_storage, is_interface_scene, 0x270);
CHECK_OFFSET(s_render_view_storage, flags, 0x274);
CHECK_OFFSET(s_render_view_storage, is_rendering_light, 0x278);
CHECK_OFFSET(s_render_view_storage, uses_detail_override, 0x279);
CHECK_SIZE(s_render_view_storage, 0x27c);

#endif

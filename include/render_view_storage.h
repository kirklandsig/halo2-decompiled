#ifndef RENDER_VIEW_STORAGE_H
#define RENDER_VIEW_STORAGE_H

/* The view that is being drawn: its camera, its projection, what else is known about it, and the flags of
   the light that is being drawn in it. */

#include <stddef.h>
#include "camera_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"

/* is_interface_scene is set while a scene is drawn inside the interface. uses_detail_override makes
   materials and textures use more detail; it is set for zoomed views, among others.
   flags describe the light while is_rendering_light is set. Bit 0: it shines in all directions. Bit 1: it
   has a second color. Bit 2: it casts a shadow. Bit 3: the edge of the shadow is filtered. Bit 4 without
   bit 5: it stands for the shadow of a single object and uses the small shadow map. Bit 6: the shadow map
   covers only a marked object. */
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

typedef char assert_render_view_offset_0[(offsetof(s_render_view_storage, camera) == 0x0) ? 1 : -1];
typedef char assert_render_view_offset_74[(offsetof(s_render_view_storage, projection) == 0x74) ? 1 : -1];
typedef char assert_render_view_offset_134[(offsetof(s_render_view_storage, view_context) == 0x134) ? 1 : -1];
typedef char assert_render_view_offset_270[(offsetof(s_render_view_storage, is_interface_scene) == 0x270) ? 1 : -1];
typedef char assert_render_view_offset_274[(offsetof(s_render_view_storage, flags) == 0x274) ? 1 : -1];
typedef char assert_render_view_offset_278[(offsetof(s_render_view_storage, is_rendering_light) == 0x278) ? 1 : -1];
typedef char assert_render_view_offset_279[(offsetof(s_render_view_storage, uses_detail_override) == 0x279) ? 1 : -1];
typedef char assert_render_view_size[(sizeof(s_render_view_storage) == 0x27c) ? 1 : -1];

#endif

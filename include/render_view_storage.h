#ifndef RENDER_VIEW_STORAGE_H
#define RENDER_VIEW_STORAGE_H

/* The view that is being drawn: its camera, its projection, what else is known about it, and the flags of
   the light that is being drawn in it. */

#include <stddef.h>
#include "camera_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"

/* is_interface_scene marks a scene drawn inside the interface. Cropped views, offset views and
   interface scenes set uses_detail_override to favor more detailed materials and textures.
   While is_rendering_light is set, bits 0 through 3 of flags indicate an omnidirectional light,
   a second color, a shadow and shadow filtering, respectively. Bit 4 without bit 5 selects the
   small shadow map for a single object. Bit 6 fits the map to a sphere around an object marker. */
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

#ifndef RENDER_VIEW_STORAGE_H
#define RENDER_VIEW_STORAGE_H

#include <stddef.h>
#include "camera_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"

struct s_render_view_storage
{
    s_camera_storage camera;
    s_projection_storage projection;
    s_view_context_storage view_context;
    bool field_270;
    byte unknown_271[3];
    dword field_274;
    byte field_278;
    bool field_279;
    byte unknown_27a[2];
};

extern s_render_view_storage g_render_view_storage;
#define g_4ba014 (g_render_view_storage.field_274)
#define g_4ba018 (g_render_view_storage.field_278)
#define g_4ba019 (g_render_view_storage.field_279)

typedef char assert_render_view_offset_0[(offsetof(s_render_view_storage, camera) == 0x0) ? 1 : -1];
typedef char assert_render_view_offset_74[(offsetof(s_render_view_storage, projection) == 0x74) ? 1 : -1];
typedef char assert_render_view_offset_134[(offsetof(s_render_view_storage, view_context) == 0x134) ? 1 : -1];
typedef char assert_render_view_offset_270[(offsetof(s_render_view_storage, field_270) == 0x270) ? 1 : -1];
typedef char assert_render_view_offset_274[(offsetof(s_render_view_storage, field_274) == 0x274) ? 1 : -1];
typedef char assert_render_view_offset_278[(offsetof(s_render_view_storage, field_278) == 0x278) ? 1 : -1];
typedef char assert_render_view_offset_279[(offsetof(s_render_view_storage, field_279) == 0x279) ? 1 : -1];
typedef char assert_render_view_size[(sizeof(s_render_view_storage) == 0x27c) ? 1 : -1];

#endif

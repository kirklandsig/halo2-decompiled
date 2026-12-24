#ifndef VIEW_CONTEXT_STORAGE_H
#define VIEW_CONTEXT_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"

struct s_view_context_storage
{
    long player_index;
    long local_user;
    long object_index;
    long leaf;
    long cluster;
    bool invalid;
    byte kind;
    byte unknown16[2];
    long sky_index;

    /* A saved frame carries these 0x120 bytes together. */
    union
    {
        byte frame_records[0x120];
        struct
        {
            long mode;
            byte background_and_fog[0x24];
            real primary_fog_intensity;
            byte unknown48[0x3c];
            real sky_fog_opacity;
            long fog_sheet_index;
            byte unknown8c[0x18];
            real minimum_sheet_opacity, maximum_sheet_opacity;
            real sheet_start_distance, sheet_end_distance;
            byte draws_sheets_early;
            byte unknownb5[3];
            long planar_fog_index;
            byte unknownbc[0xc];
            real planar_fog_intensity;
            byte unknowncc[4];
            real planar_fog_depth;
            byte unknownd4[0x28];
            real blend;
            real distortion;
            real strength;
            byte unknown108[4];
            dword flags;
            byte unknown110[0x14];
            real fog_plane_distance, planar_fog_blend;
            byte unknown12c[4];
            bool uses_layered_planar_fog;
            byte unknown131[0xb];
        };
    };
};

#include "render_view_storage.h"
#define g_render_local_player_index (g_render_view_storage.view_context.local_user)
typedef char assert_view_context_offset_0[(offsetof(s_view_context_storage, player_index) == 0x0) ? 1 : -1];
typedef char assert_view_context_offset_4[(offsetof(s_view_context_storage, local_user) == 0x4) ? 1 : -1];
typedef char assert_view_context_offset_8[(offsetof(s_view_context_storage, object_index) == 0x8) ? 1 : -1];
typedef char assert_view_context_offset_c[(offsetof(s_view_context_storage, leaf) == 0xc) ? 1 : -1];
typedef char assert_view_context_offset_10[(offsetof(s_view_context_storage, cluster) == 0x10) ? 1 : -1];
typedef char assert_view_context_offset_14[(offsetof(s_view_context_storage, invalid) == 0x14) ? 1 : -1];
typedef char assert_view_context_offset_15[(offsetof(s_view_context_storage, kind) == 0x15) ? 1 : -1];
typedef char assert_view_context_offset_18[(offsetof(s_view_context_storage, sky_index) == 0x18) ? 1 : -1];
typedef char assert_view_context_offset_1c[(offsetof(s_view_context_storage, mode) == 0x1c) ? 1 : -1];
typedef char assert_view_context_offset_20[(offsetof(s_view_context_storage, background_and_fog) == 0x20) ? 1 : -1];
typedef char assert_view_context_offset_44[(offsetof(s_view_context_storage, primary_fog_intensity) == 0x44) ? 1 : -1];
typedef char assert_view_context_offset_84[(offsetof(s_view_context_storage, sky_fog_opacity) == 0x84) ? 1 : -1];
typedef char assert_view_context_offset_88[(offsetof(s_view_context_storage, fog_sheet_index) == 0x88) ? 1 : -1];
typedef char assert_view_context_offset_a4[(offsetof(s_view_context_storage, minimum_sheet_opacity) == 0xa4) ? 1 : -1];
typedef char assert_view_context_offset_a8[(offsetof(s_view_context_storage, maximum_sheet_opacity) == 0xa8) ? 1 : -1];
typedef char assert_view_context_offset_ac[(offsetof(s_view_context_storage, sheet_start_distance) == 0xac) ? 1 : -1];
typedef char assert_view_context_offset_b0[(offsetof(s_view_context_storage, sheet_end_distance) == 0xb0) ? 1 : -1];
typedef char assert_view_context_offset_b4[(offsetof(s_view_context_storage, draws_sheets_early) == 0xb4) ? 1 : -1];
typedef char assert_view_context_offset_b8[(offsetof(s_view_context_storage, planar_fog_index) == 0xb8) ? 1 : -1];
typedef char assert_view_context_offset_c8[(offsetof(s_view_context_storage, planar_fog_intensity) == 0xc8) ? 1 : -1];
typedef char assert_view_context_offset_d0[(offsetof(s_view_context_storage, planar_fog_depth) == 0xd0) ? 1 : -1];
typedef char assert_view_context_offset_fc[(offsetof(s_view_context_storage, blend) == 0xfc) ? 1 : -1];
typedef char assert_view_context_offset_100[(offsetof(s_view_context_storage, distortion) == 0x100) ? 1 : -1];
typedef char assert_view_context_offset_104[(offsetof(s_view_context_storage, strength) == 0x104) ? 1 : -1];
typedef char assert_view_context_offset_10c[(offsetof(s_view_context_storage, flags) == 0x10c) ? 1 : -1];
typedef char assert_view_context_offset_124[(offsetof(s_view_context_storage, fog_plane_distance) == 0x124) ? 1 : -1];
typedef char assert_view_context_offset_128[(offsetof(s_view_context_storage, planar_fog_blend) == 0x128) ? 1 : -1];
typedef char assert_view_context_offset_130[(offsetof(s_view_context_storage, uses_layered_planar_fog) == 0x130) ? 1 : -1];

typedef char assert_view_context_size[(sizeof(s_view_context_storage) == 0x13c) ? 1 : -1];

#endif

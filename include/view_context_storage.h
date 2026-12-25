/* What the renderer knows about the view it draws besides its camera: whose view it is, where in the level
   the camera is, which sky it sees and the fog. It is a part of g_render_view_storage. */

#ifndef VIEW_CONTEXT_STORAGE_H
#define VIEW_CONTEXT_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

/* player_index is the number of the view, 0 to 3, and NONE while the interface over all views is drawn.
   local_user is the local player whose view it is, or NONE.
   If the camera lookup fails, invalid is set. The view keeps its last cluster and leaf if both are
   in range, otherwise both become NONE.
   kind tells whether a sky can be seen from the cluster, and sky_index which one. */
struct s_view_context_storage
{
    long player_index;
    long local_user;
    long controller_index;
    long leaf;
    long cluster;
    bool invalid;
    byte kind;
    byte unknown16[2];
    long sky_index;

    /* The fog of the view, as fog_state_compute_for_view fills it in (s_view_fog_state in
       fog_view_state.cpp). Saved frames keep these 0x120 bytes too. Intensities and opacities go from 0 to 1.
       The sheets are the drifting fog that fog_sheets.cpp draws. The planar fog lies behind a plane, and
       planar_fog_blend is how deep the viewer is in it. sky_fog_opacity is how much of the sky the fog hides.
       blend is how far brightness_threshold (the brightness above which things glow) and strength replace the usual
       settings of the glow. */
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
            real brightness_threshold;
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
CHECK_OFFSET(s_view_context_storage, player_index, 0x0);
CHECK_OFFSET(s_view_context_storage, local_user, 0x4);
CHECK_OFFSET(s_view_context_storage, controller_index, 0x8);
CHECK_OFFSET(s_view_context_storage, leaf, 0xc);
CHECK_OFFSET(s_view_context_storage, cluster, 0x10);
CHECK_OFFSET(s_view_context_storage, invalid, 0x14);
CHECK_OFFSET(s_view_context_storage, kind, 0x15);
CHECK_OFFSET(s_view_context_storage, sky_index, 0x18);
CHECK_OFFSET(s_view_context_storage, mode, 0x1c);
CHECK_OFFSET(s_view_context_storage, background_and_fog, 0x20);
CHECK_OFFSET(s_view_context_storage, primary_fog_intensity, 0x44);
CHECK_OFFSET(s_view_context_storage, sky_fog_opacity, 0x84);
CHECK_OFFSET(s_view_context_storage, fog_sheet_index, 0x88);
CHECK_OFFSET(s_view_context_storage, minimum_sheet_opacity, 0xa4);
CHECK_OFFSET(s_view_context_storage, maximum_sheet_opacity, 0xa8);
CHECK_OFFSET(s_view_context_storage, sheet_start_distance, 0xac);
CHECK_OFFSET(s_view_context_storage, sheet_end_distance, 0xb0);
CHECK_OFFSET(s_view_context_storage, draws_sheets_early, 0xb4);
CHECK_OFFSET(s_view_context_storage, planar_fog_index, 0xb8);
CHECK_OFFSET(s_view_context_storage, planar_fog_intensity, 0xc8);
CHECK_OFFSET(s_view_context_storage, planar_fog_depth, 0xd0);
CHECK_OFFSET(s_view_context_storage, blend, 0xfc);
CHECK_OFFSET(s_view_context_storage, brightness_threshold, 0x100);
CHECK_OFFSET(s_view_context_storage, strength, 0x104);
CHECK_OFFSET(s_view_context_storage, flags, 0x10c);
CHECK_OFFSET(s_view_context_storage, fog_plane_distance, 0x124);
CHECK_OFFSET(s_view_context_storage, planar_fog_blend, 0x128);
CHECK_OFFSET(s_view_context_storage, uses_layered_planar_fog, 0x130);

CHECK_SIZE(s_view_context_storage, 0x13c);

#endif

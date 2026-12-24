// @flags /O2 /Ob1 /arch:SSE /Gr
/* RENDER_DEPTH_LAYER.CPP: depth range setup */

#include "base_definitions.h"
#include "globals.h"
#include "frame_storage.h"
#include "depth_parameters_storage.h"
#include <xtl.h>

struct s_cache_record;
struct s_cache_record_state
{
    long count;
    dword first_draw_index;
    s_cache_record *records;
    void *buffer;
    byte is_depth_layer_active;
    bool available;
    byte unknown12[2];
};

extern s_cache_record_state g_transparent_queue;
extern real g_render_near_depth, g_render_far_depth;
extern long g_render_main_target_index;
extern bool g_bloom_mask_drawn;

void surface_select_with_viewport(short index, short element, bool use_depth);
void render_target_clear_full_screen(void);
void device_state_write_cached(D3DRENDERSTATETYPE state, dword value);

// Also defines g_4b893c (nothing else defines it). An earlier build of this body padded matched render_target_clear_full_screen (LTCG stack
// alignment: a 'push ecx' here, render_target_clear_full_screen's frame 0x30 -> 0x34); that no longer happens since tools/build.py holds
// the SDK's viewport and clear calls outside the link's alignment plan (LIBRARY_OUTSIDE).
real g_4b893c;

// Starts a layer of the view: sets the near and far planes, clears the near layer, empties the sorted list.
// @retail 0x13450
bool depth_range_apply_parameters(s_render_depth_layer const *parameters)
{
    g_render_current_depth_layer = *parameters;
    g_bloom_mask_drawn = false;
    depth_value_store(&g_render_near_depth, (1.0f / g_render_clip_distances.hi) * g_render_clip_distances.lo * 16777215.0f);
    depth_value_store(&g_render_far_depth, (1.0f / g_render_clip_distances.hi) * g_render_clip_distances.hi * 16777215.0f);
    if (parameters->mode == 1 || parameters->mode == 2)
    {
        if (parameters->mode == 1)
        {
            depth_value_store(&g_render_near_depth, parameters->distance * (1.0f / g_render_clip_distances.hi) * 16777215.0f);
        }
        else if (parameters->mode == 2)
        {
            depth_value_store(&g_render_far_depth, parameters->distance * (1.0f / g_render_clip_distances.hi) * 16777215.0f);
            g_render_main_target_index = 18;
            surface_select_with_viewport(18, 0, true);
            if (g_frame_storage.scaled && !g_render_main_target_index) render_target_clear_full_screen();
            D3DDevice_Clear(0, 0, 0xf3, 0, 1.0f, 0);
        }
    }
    D3DDevice_SetDepthClipPlanes(g_render_near_depth, g_render_far_depth, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
    device_state_write_cached(D3DRS_DEPTHCLIPCONTROL, 0);
    g_transparent_queue.count = 0;
    g_transparent_queue.first_draw_index = 0;
    g_transparent_queue.is_depth_layer_active = true;
    g_transparent_queue.available = true;
    g_4b893c = 0.0f;
    return true;
}

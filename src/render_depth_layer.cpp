// @flags /O2 /Ob1 /arch:SSE /Gr
/* Sets up the depth range that a view is drawn in. A view with depth of field is drawn in two layers, first
   the part beyond the split distance and then the part before it; any other view is drawn in one. */

#include "base_definitions.h"
#include "globals.h"
#include "frame_storage.h"
#include "depth_parameters_storage.h"
#include <xtl.h>

struct s_cache_record;

/* the queue of transparent items that are sorted before they are drawn */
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

// Set to 0 at the start of each layer and read nowhere.
real g_4b893c;

// Starts a layer of the view: sets its depth range and empties the transparent queue. Mode 0 is the whole range,
// mode 1 the part beyond the given distance and mode 2 the part before it. Mode 2 clears render target 18
// and draws into it. Depths are fractions of the far clip distance, scaled to 16777215, the largest value of a
// 24-bit depth buffer. The result is always true.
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
            // Never true here, as the target is 18. Written this way to match the original's code.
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

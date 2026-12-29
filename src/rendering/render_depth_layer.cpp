// @flags /O2 /Ob1 /arch:SSE /Gr
/* Sets the depth range for one pass of a view, a depth layer. When render_view_draw_scene splits a view for
   depth of field, it draws beyond the split distance first and the nearer part second.
   An unsplit view is a single layer with the whole clip range. */

#include "base_definitions.h"
#include "globals.h"
#include "frame_storage.h"
#include "depth_of_field_layers.h"
#include <xtl.h>
#include "render_depth_layer.h"
#include "render_device.h"
#include "render_mode_pass.h"
#include "render_filters_and_visibility.h"
#include "render_state_cache.h"

extern real g_render_near_depth, g_render_far_depth;

// Set to 0 at the start of each layer and read nowhere.
// The checker takes the address of this unlisted global from its name.
real g_4b893c;

// Sets the layer's depth range, empties the transparent queue and always returns true.
// The near layer selects and clears its own color target and clears the shared depth and stencil buffer.
// Depths are fractions of the far clip distance scaled and clamped to the 24-bit range of 0 to 16777215.
// @retail 0x13450
bool depth_range_apply_parameters(s_render_depth_layer const *parameters)
{
	g_render_current_depth_layer = *parameters;
	g_bloom_mask_pass_started = false;
	depth_value_store(&g_render_near_depth, (1.0f / g_render_clip_distances.hi) * g_render_clip_distances.lo * k_maximum_depth);
	depth_value_store(&g_render_far_depth, (1.0f / g_render_clip_distances.hi) * g_render_clip_distances.hi * k_maximum_depth);
	if (parameters->mode == _depth_layer_far || parameters->mode == _depth_layer_near)
	{
		if (parameters->mode == _depth_layer_far)
		{
			depth_value_store(&g_render_near_depth, parameters->distance * (1.0f / g_render_clip_distances.hi) * k_maximum_depth);
		}
		else if (parameters->mode == _depth_layer_near)
		{
			depth_value_store(&g_render_far_depth, parameters->distance * (1.0f / g_render_clip_distances.hi) * k_maximum_depth);
			g_render_main_target_index = _render_target_screen_copy;
			surface_select_with_viewport(_render_target_screen_copy, 0, true);
			// Never true here, as the target is not the frame buffer.
			if (g_frame_storage.scaled && !g_render_main_target_index)
				render_target_clear_full_screen();
			D3DDevice_Clear(0, 0, k_device_clear_color | k_device_clear_depth | k_device_clear_stencil, 0, 1.0f, 0);
		}
	}
	D3DDevice_SetDepthClipPlanes(g_render_near_depth, g_render_far_depth, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
	device_state_write_cached(D3DRS_DEPTHCLIPCONTROL, _depth_clip_control_default);
	g_transparent_queue.count = 0;
	g_transparent_queue.first_draw_index = 0;
	g_transparent_queue.is_depth_layer_active = true;
	g_transparent_queue.has_not_overflowed = true;
	g_4b893c = 0.0f;
	return true;
}

/* Begins and draws a pass of the renderer: one walk over the objects that need a certain mode of drawing.
   Most render passes draw from the queue for the view, a light or its shadow casters.
   The HUD uses the same pass setup and draws its own elements.
   The pass settings select the target and tell the renderer what to clear before drawing. */

#ifndef RENDER_MODE_PASS_H
#define RENDER_MODE_PASS_H

#include "base_definitions.h"
#include "render_queue_sources.h"
#include "render_view_storage.h"
#include "render_modes.h"
#include "render_targets.h"
#include "timed_effect.h"
#include "render_device.h"
#include "render_filters_and_visibility.h"
#include "render_queue.h"
#include "render_pass_states.h"

#define k_shadow_map_clear_color 0xffffff

extern byte g_transparent_objects_rendering;
extern byte g_first_person_rendering;
extern bool g_bloom_mask_pass_started;

extern long g_render_active_mode; /* e_render_mode, or _render_mode_none after a skipped or finished pass. */
extern long g_render_mode_target; /* The pass's target. render_mode_end resets it to NONE. */
extern long g_render_main_target_index;
extern void *g_render_active_mode_group; /* The source group number stored as a pointer. */
extern s_record_sources *g_render_active_mode_sources;

extern bool g_render_pass_before_lights_enabled;
extern bool g_render_pass_after_lights_enabled;
extern bool g_render_glow_pass_enabled;

/* Begins a pass: selects its target, clears it if needed and sets the drawing states. Returns true when the caller
   can draw. Returns false and leaves the target alone if the pass is switched off or if it draws from a queue in which
   no source needs its mode.
   After true the caller draws and calls render_mode_end. After false it does neither.
   The stencil setting follows the requested mode in both cases. The offscreen and lightmap modes write zero to the
   stencil where they draw (true is _stencil_mode_write_0). All other modes turn it off (_stencil_mode_off).
   render_mode_begin_pass and the passes drawn inline share this setup. */
PRIVATE __forceinline bool render_mode_begin(long mode)
{
	bool enabled = true;
	long group = g_render_mode_pass_table[mode].group;
	s_render_mode_pass const *settings = &g_render_mode_pass_table[mode];
	s_record_sources *sources = &g_render_queues.groups[group];

	/* A mode that draws from a queue needs a source there that requests it. */
	if (RENDER_MODE_FLAG(mode) & k_render_modes_with_queue)
		enabled = (sources->flags & RENDER_MODE_FLAG(mode)) != 0;
	if (enabled)
	{
		switch (mode)
		{
		case _render_mode_after_lights: enabled = g_render_pass_after_lights_enabled; break;
		case _render_mode_before_lights: enabled = g_render_pass_before_lights_enabled; break;
		case _render_mode_bloom_mask: enabled = g_render_glow_pass_enabled; break;
		}
	}
	if (enabled)
	{
		g_render_active_mode = mode;
		g_render_active_mode_group = (void *)group;
		g_render_active_mode_sources = sources;
		long target = settings->target;

		/* NONE selects the main target, or for the shadow casters one of the two shadow maps. */
		if (target == NONE)
			target = mode == _render_mode_shadow_casters ?
				((bool)((g_render_view_storage.flags >> _view_light_is_object_shadow_bit) & 1) &&
				!(bool)((g_render_view_storage.flags >> _view_light_uses_full_shadow_map_bit) & 1) ?
					_render_target_object_shadow : _render_target_shadow_map) :
				g_render_main_target_index;
		g_render_mode_target = target;
		surface_select_with_viewport((short)target, 0, true);
		if (settings->clear_flags)
		{
			/* Transparent objects and first-person geometry reuse the contents of the target. */
			if (!g_transparent_objects_rendering && !g_first_person_rendering)
				render_target_clear(settings->clear_flags, settings->background_color,
					settings->clear_depth, settings->clear_stencil);
		}
		else if (mode == _render_mode_shadow_casters)
		{
			/* The small shadow map clears to white. The other map clears depth and stencil. */
			if ((bool)((g_render_view_storage.flags >> _view_light_is_object_shadow_bit) & 1) &&
				!(bool)((g_render_view_storage.flags >> _view_light_uses_full_shadow_map_bit) & 1))
				render_target_clear(k_clear_color, k_shadow_map_clear_color, 0.0f, 0);
			else
				render_target_clear(k_clear_depth | k_clear_stencil, 0, 1.0f, 0);
		}

		/* The frame modes that nothing sets suppress the pass's stipple setting. */
		bool set_stipple_mode = g_frame_parameters.mode < k_first_unused_frame_mode ||
			g_frame_parameters.mode > k_last_unused_frame_mode;
		if (set_stipple_mode)
			render_state_set_stipple_mode(settings->stipple_mode);
		else
			render_state_set_stipple_mode(_stipple_mode_off);

		/* The repeated assignments to enabled match the original's code. */
		switch (mode)
		{
		case _render_mode_shadow_casters: enabled = true; shadow_map_states_begin(); break;
		case _render_mode_shadow_receivers: enabled = true; shadow_compare_states_begin(); break;
		case _render_mode_lightmap: case _render_mode_fog: enabled = true; break;
		case _render_mode_bloom_mask: g_bloom_mask_pass_started = 1; enabled = true; break;
		}
	}
	else
		g_render_active_mode = _render_mode_none;
	render_state_set_stencil_mode(mode == _render_mode_lightmap || mode == _render_mode_offscreen);
	return enabled;
}

/* Runs a whole pass on its queue, unless render_mode_begin refuses it. The original puts this code into each caller,
   with the values of the mode's table entry. render_mode_draw_configured in render_lights_shadows_sky.cpp does the same
   through render_mode_begin_pass. */
PRIVATE __forceinline void draw_render_mode(long mode)
{
	if (render_mode_begin(mode))
	{
		render_mode_draw_queue();
		render_mode_end();
	}
}

#endif

/* The render modes and the record of what the renderer sets up for each. A render mode stands for one pass of the
   renderer over the world, its lights, its effects or the interface. g_render_mode_pass_table has one record for each
   mode and tells render_mode_begin (render_mode_pass.h) which queue to draw from, which target to use and what to
   clear. */

#ifndef RENDER_MODES_H
#define RENDER_MODES_H

#include "base_definitions.h"
#include "layout_checks.h"

/* A render mode's number selects the corresponding stage in a material's shader. The numbers are not the order of
   drawing. In a view of the world the order is offscreen, lightmap, light transfer, before lights, second before
   lights, last before lights, the lights, after lights, fog, water, transparent and bloom mask (render_view_passes).
   For each light it is shadow casters, shadow receivers, light offscreen, light color and light second color
   (light_render). Both leave out passes that they do not need.
   Modes 4, 9, 22 and 23 have table entries but no named passes. The queue mask includes mode 23. */
enum e_render_mode
{
	_render_mode_none = 0,
	_render_mode_offscreen = 1,  /* into _render_target_offscreen */
	_render_mode_after_lights = 2,
	_render_mode_lightmap = 3,
	/* objects whose vertices get their light by weights stored with the model (light_transfer_light_object) */
	_render_mode_light_transfer = 5,
	_render_mode_water = 6,
	_render_mode_last_before_lights = 7,
	_render_mode_before_lights = 8,
	_render_mode_shadow_casters = 10,
	_render_mode_shadow_receivers = 11,
	_render_mode_light_color = 12,
	_render_mode_light_second_color = 13,
	_render_mode_light_offscreen = 14,  /* what a light adds to _render_target_offscreen, before its colors */
	_render_mode_transparent = 15,
	_render_mode_fog = 16,
	_render_mode_bloom_mask = 17,
	_render_mode_transparent_object = 18,
	_render_mode_transparent_object_fog = 19,
	_render_mode_second_before_lights = 20,
	_render_mode_object_overlay = 21,
	_render_mode_interface = 24,
	k_render_mode_count = 25,
};

/* The bit of a mode in a mask of stages: those that a material's shader has (stage_mask in s_shader_stage_group) or
   those that the sources of a queue ask for (flags in s_record_sources) */
#define RENDER_MODE_FLAG(mode) (1 << (mode))

/* Together these AND and OR masks leave the material's set of passes unchanged in the queue. */
#define k_keep_all_pass_flags (~0UL)
#define k_add_no_pass_flags 0

enum
{
	/* The modes that draw from a render queue: all but 0, 4, 9, 22 and 24 */
	k_render_modes_with_queue = 0xbffdee,
};

/* What one mode draws from and into, and what it clears first.
   A target of NONE selects the main target except for the shadow casters, which draw into a shadow map.
   Zero clear_flags skip clearing except for the shadow casters, which clear according to the shadow map.
   The group selects the render queue. stipple_mode is for render_state_set_stipple_mode. Stippling draws a pattern of
   pixels to represent opacity.
   Nothing reads unused14, unknown1a and unknown20. */
struct s_render_mode_pass
{
	long target;
	dword clear_flags;  /* k_clear_* flags, ignored for transparent objects and first-person geometry */
	dword background_color;  /* packed color */
	real clear_depth;
	byte clear_stencil;
	long unused14;
	short stipple_mode;
	short unknown1a;
	long group;  /* e_render_queue, or NONE for mode zero */
	long unknown20;  /* next row number except in the final entry */
};
CHECK_SIZE(s_render_mode_pass, 0x24);

extern s_render_mode_pass const g_render_mode_pass_table[k_render_mode_count];

#endif

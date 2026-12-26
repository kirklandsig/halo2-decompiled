#ifndef RENDER_MODES_STORAGE_H
#define RENDER_MODES_STORAGE_H

/* The table of the render modes, the numbered passes in which the world, its lights and its effects are
   drawn. render_mode_begin (selected_source_pass.h) reads from it how the pass of a mode starts. */

#include "base_definitions.h"
#include "layout_checks.h"

/* The numbered passes. A material's shader has a stage for each, so a stage and a render mode are the same
   number. The names say what a pass draws or, where nothing tells its purpose, when it is drawn. Modes 4, 9,
   22 and 23 have a row in the table below and no other use. */
enum e_render_mode
{
	_render_mode_none = 0,
	_render_mode_offscreen = 1,  /* the first pass of a view, into _render_target_offscreen */
	_render_mode_after_lights = 2,
	_render_mode_lightmap = 3,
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

/* The bit of a mode in the masks that tell in which stages a material draws */
#define RENDER_MODE_FLAG(mode) (1 << (mode))

enum
{
	/* The modes that draw from a render queue: all but 0, 4, 9, 22 and 24 */
	k_render_modes_with_queue = 0xbffdee,
};

/* A target of NONE selects the main target except for the shadow casters, which draw into a shadow map.
   Zero clear_flags skip clearing except for the shadow casters, which clear according to the shadow map.
   The group selects the render queue. The stipple_mode field supplies render_state_set_stipple_mode.
   The pass setup leaves field_14 and unknown20 unused. */
struct s_render_mode_pass
{
	long target;
	dword clear_flags, background_color;
	real clear_depth;
	byte clear_stencil;
	long field_14;
	short stipple_mode, unknown1a;
	long group, unknown20;
};

extern s_render_mode_pass const g_render_mode_pass_table[k_render_mode_count];
CHECK_SIZE(s_render_mode_pass, 0x24);

#endif

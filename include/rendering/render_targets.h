/* The renderer draws into the frame buffer and a set of textures. Several passes reuse the same memory for
   different pictures, including shadows, reflections and screen effects. */

#ifndef RENDER_TARGETS_H
#define RENDER_TARGETS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The targets the renderer draws into or reads as textures. In src/rendering/render_device.cpp,
   surface_select_with_viewport selects the surface and texture_stage_bind_render_target selects the
   texture. Some come from the frame buffers instead of g_render_targets. Sizes are in pixels. */
enum e_render_target
{
	/* The frame buffer that is drawn into. As a texture too it is the frame being drawn. */
	_render_target_frame_buffer = 0,
	/* 640 by 480, with memory of its own. The two half-size targets and _render_target_current_frame reuse it. */
	_render_target_offscreen = 1,
	_render_target_unused_2 = 2,  /* Nothing draws into it. Its viewport would be the view's part of the screen. */
	/* The depth buffer, written and read as a color */
	_render_target_depth_as_color = 3,
	_render_target_front_buffer = 4,  /* the frame buffer on the screen, which holds the previous frame */
	/* 320 by 240 */
	_render_target_half_size_first = 5,
	_render_target_half_size_second = 6,
	/* 160 by 120, in the memory of _render_target_shadow_map */
	_render_target_quarter_size_first = 7,
	_render_target_quarter_size_second = 8,
	/* The shadow map of a light. Its allocation is 512 by 512, but the dimensions vary with the light.
	   Object shadows reuse its memory. */
	_render_target_shadow_map = 9,
	/* The shadow of a single object, 128 by 128, and the place to blur it */
	_render_target_object_shadow = 10,
	_render_target_object_shadow_blur = 11,
	_render_target_shadow_shared_128 = 12,  /* Another 128 by 128 surface in shadow map memory. */
	/* What the shader of a light or the first extra shader of a material draws, 256 by 256, in the memory of
	   _render_target_shadow_map */
	_render_target_shader_texture = 13,
	/* For a picture of the view's brightness and a curve of 64 by 64 pixels that stretches it to the full range
	   (exposure_update). The game only resets the exposure, so it fills neither. */
	_render_target_exposure_sample = 14,
	_render_target_exposure_curve = 15,
	/* Two small textures of 64 by 64, for lens flares, the crosshair and the second extra shader */
	_render_target_small_first = 16,
	_render_target_small_second = 17,
	/* A copy of the screen in memory borrowed from the texture cache, or the near layer of depth of field */
	_render_target_screen_copy = 18,
	/* 320 by 240, in the memory of _render_target_shadow_map, for blending drifting fog sheets */
	_render_target_fog_sheets = 19,
	/* Preferred to _render_target_screen_copy when it has memory, which nothing here gives it */
	_render_target_second_screen_copy = 20,
	/* Two 512 by 256 textures in the memory of the shadow map */
	_render_target_sky_reflection = 21,
	_render_target_water_refraction = 22,
	/* As a texture the frame being drawn, just like _render_target_frame_buffer. It has no surface to draw into.
	   Its entry shares 320 by 240 pixels of the offscreen target. */
	_render_target_current_frame = 23,
	/* As a texture the same as _render_target_depth_as_color, with red and blue exchanged */
	_render_target_depth_as_swapped_color = 24,
	/* The results of the filters of a screen effect, in the memory of _render_target_shadow_map */
	_render_target_filter_first = 25,
	_render_target_filter_second = 26,
	_render_target_filter_third = 27,
	/* The motion sensor, in the memory of _render_target_small_first */
	_render_target_radar = 29,
	/* Six surfaces of one texture */
	_render_target_shared_first = 33,
	_render_target_shared_last = 38,
	k_render_target_count = 39,
};

/* Where the memory of a target comes from (s_render_target::allocation_kind) */
enum e_render_target_memory
{
	_render_target_memory_none = 0,
	_render_target_memory_own = 1,
	_render_target_memory_shared = 2,  /* inside the memory of another target */
	_render_target_memory_borrowed = 3,  /* from the texture cache */
};

/* Sizes in pixels */
enum
{
	k_screen_width = 640,
	k_screen_height = 480,
	k_shadow_map_size = 512,
	k_object_shadow_map_size = 128,  /* _render_target_object_shadow */
	k_small_target_size = 64,  /* _render_target_small_first and _render_target_small_second */
};

/* The words with which the graphics device describes a texture or surface. The first one holds the kind of
   resource and one reference to it. A packed size, which render_target_set_size makes, holds the width and the
   height less one and the length of a row in 64 bytes less one. */
enum
{
	k_texture_header_common = 0x40001,
	k_surface_header_common = 0x50001,
	k_linear_color_format = 0x11229,  /* one level of 32-bit colors, row after row */
	k_linear_swapped_color_format = 0x13f29,  /* the same with red and blue exchanged */
	k_screen_packed_size = 0x271df27f,
	k_shadow_map_packed_size = 0x1f1ff1ff,
};

/* The places of these words in the header of a texture or surface */
enum
{
	_resource_header_common = 0,
	_resource_header_data = 1,
	_resource_header_lock = 2,
	_resource_header_format = 3,
	_resource_header_size = 4,  /* the packed size of a linear target, otherwise 0 */
	_resource_header_parent = 5,  /* surfaces only: the texture they belong to */
};

/* The parts of a target that render_target_clear clears. Flags 2, 4, 8 and 0x10 are single channels, of which
   only the last is used. */
enum
{
	k_clear_color = 1,
	k_clear_alpha = 0x10,
	k_clear_depth = 0x20,
	k_clear_stencil = 0x40,
};

/* The same parts in the numbers of the graphics device */
enum
{
	k_device_clear_depth = 1,
	k_device_clear_stencil = 2,
	k_device_clear_alpha = 0x80,
	k_device_clear_color = 0xf0,
};

enum
{
	k_render_target_level_limit = 4,
	k_render_target_texture_words = 5,
	k_render_target_surface_words = 6,
};

/* An entry of g_render_targets: the memory of a target, its size and the headers that describe it to the graphics
   device. texture_header describes the whole target, for shaders that read it. level_surfaces describes up to
   k_render_target_level_limit levels, for passes that draw into them. The first level has the full size and each
   further one half the width and height of the one before.
   allocation_offset counts how much of the entry's memory allocate_entry_bytes has handed out to smaller targets.
   Lookups skip targets pending release.
   The texture cache can reclaim the memory of a borrowed target, pending or not, through render_target_release.
   That function waits a limited time for the graphics chip. */
struct s_render_target
{
	long allocation_kind;  /* e_render_target_memory */
	long texture_header[k_render_target_texture_words];  /* by the _resource_header_* places */
	long level_surfaces[k_render_target_level_limit][k_render_target_surface_words];
	long level_surface_count;  /* number of surface headers, at most k_render_target_level_limit */
	long level_byte_count;  /* total bytes of the levels with surface headers */
	long width;
	long height;
	void *data;
	long allocation_offset;
	byte unknown90[4];
	bool is_linear;
	byte is_pending_release;
	byte unknown96[2];
};
CHECK_SIZE(s_render_target, 0x98);
CHECK_OFFSET(s_render_target, allocation_offset, 0x8c);

extern s_render_target g_render_targets[k_render_target_count];

/* Updates width and height in pixels. Only linear targets store packed dimensions and pitch in the texture and first
   surface headers. Other targets get zero in both fields. */
void __fastcall render_target_set_size(long index, dword width, dword height);

#endif

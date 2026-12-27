/* The map supplies the renderer's shared bitmaps, vertex shaders and default material.
   Screen transitions use the filter, ring, slide and overlay bitmaps. */

#ifndef RENDER_GLOBALS_DEFINITION_H
#define RENDER_GLOBALS_DEFINITION_H

#include "tag_links.h"
#include "layout_checks.h"

/* The entries of vertex_shaders, named by what is drawn with them */
enum e_global_vertex_shader
{
	_global_vertex_shader_four_textures = 1,  /* each with a transform of its own */
	_global_vertex_shader_world_shapes = 2,  /* untextured */
	_global_vertex_shader_decal = 3,
	_global_vertex_shader_textured_shapes = 4,  /* such as contrails */
	_global_vertex_shader_sprite = 10,
	_global_vertex_shader_screen_filter = 12,
	_global_vertex_shader_screen_shapes = 13,  /* untextured */
	_global_vertex_shader_interface_quad = 14,
	_global_vertex_shader_sprite_at_depth = 16,
	_global_vertex_shader_bitmap_quad = 20,
	_global_vertex_shader_weather_layer = 21,
	_global_vertex_shader_weather_particles = 22,
	_global_vertex_shader_ground_shadow = 23,
};

/* The first render globals block of the loaded map. Shader slots use e_global_vertex_shader. */
struct s_render_globals_definition
{
	/* _engine_texture_light_bitmap binds this for a spherical light, _engine_texture_spherical_light for any. */
	s_tag_reference spherical_light_bitmap;
	s_tag_reference bitmap0c; /* Bound by _engine_texture_globals_0c. Nothing here shows its purpose. */
	/* The fog passes look up the depth in the first bitmap of this tag. Shaders can ask for the first two
	   with _engine_texture_depth_lookup_first and _engine_texture_depth_lookup_second. */
	s_tag_reference depth_lookup_bitmap;
	s_tag_reference first_filter;
	s_tag_reference rings;
	s_tag_reference last_filter;
	s_tag_reference round_spot;  /* ground shadows, the glow of lens flares and sprites without a bitmap */
	s_tag_reference slide;
	s_tag_reference overlay;
	byte unknown48[0x58 - 0x48];
	long vertex_shader_count;
	s_tag_reference *vertex_shaders;
	/* The renderer indexes these three defaults by e_bitmap_type, starting with the flat bitmap. */
	s_tag_reference default_bitmap;
	s_tag_reference default_volume_bitmap;
	s_tag_reference default_cube_map_bitmap;
	byte unknown78[0xcc - 0x78];
	s_tag_reference default_material;
};

CHECK_SIZE(s_render_globals_definition, 0xd4);
CHECK_OFFSET(s_render_globals_definition, spherical_light_bitmap.tag_index, 0x4);
CHECK_OFFSET(s_render_globals_definition, bitmap0c.tag_index, 0xc);
CHECK_OFFSET(s_render_globals_definition, depth_lookup_bitmap.tag_index, 0x14);
CHECK_OFFSET(s_render_globals_definition, first_filter.tag_index, 0x1c);
CHECK_OFFSET(s_render_globals_definition, rings.tag_index, 0x24);
CHECK_OFFSET(s_render_globals_definition, last_filter.tag_index, 0x2c);
CHECK_OFFSET(s_render_globals_definition, round_spot.tag_index, 0x34);
CHECK_OFFSET(s_render_globals_definition, slide.tag_index, 0x3c);
CHECK_OFFSET(s_render_globals_definition, overlay.tag_index, 0x44);
CHECK_OFFSET(s_render_globals_definition, default_bitmap.tag_index, 0x64);
CHECK_OFFSET(s_render_globals_definition, default_material.tag_index, 0xd0);
CHECK_OFFSET(s_render_globals_definition, vertex_shaders, 0x5c);

extern byte *g_render_globals_definition;

/* Returns the current map's render globals. Returns null after map teardown or when the map
   has no render globals. */
inline s_render_globals_definition *render_globals_get()
{
	return (s_render_globals_definition *)g_render_globals_definition;
}

#endif

/* The sprite ('prt3') and model ('PRTM') tags read by src/effects/visual_effects_particle_interfaces.cpp.
   In both tags, system_entries defines child systems attached to each particle. The names
   in marker_names can point their emission up or down instead of opposite the particle's motion. */

#ifndef PARTICLE_TAG_VIEWS_H
#define PARTICLE_TAG_VIEWS_H

#include "layout_checks.h"
#include "geometry_cache.h"
#include "particle_properties.h"
#include "real_math_types.h"

/* The flags of the 'prt3' tag that particle_on_sprite_draw reads. A live particle has separate flags. */
enum
{
	k_particle_flips_horizontally_flag = 2,  /* flip when horizontal_flip_seed is odd */
	k_particle_flips_vertically_flag = 4,  /* flip when sequence_seed is odd */
	k_particle_stops_at_last_frame_flag = 8,  /* the animation does not go back to the first frame */
	k_particle_random_sequence_flag = 0x10,
	k_particle_without_frame_blend_flag = 0x20,
	k_particle_color_mask = 0x180,  /* Either bit multiplies sprite RGB by twice the particle's RGB. */
	k_particle_quarter_turn_flag = 0x2000,
	k_particle_fixed_quad_flag = 0x10000,  /* the quad and its texture coordinates are in the tag */
};

/* How the model faces the viewer or follows its motion, and which axis it turns about. */
enum e_particle_model_orientation
{
	_particle_model_faces_camera = 0,  /* turned about its left axis */
	_particle_model_along_motion_left = 1,
	_particle_model_along_motion_up = 2,
	_particle_model_upright_left = 3,  /* upright, and it follows the camera's heading */
	_particle_model_upright_up = 4,
};

enum { k_sprite_rectangle_component_count = 4 };

struct s_stream_description;
struct s_effect_particle_system_definition;

/* The flags that every particle and particle model tag starts with. The render functions
   (src/effects/particle_render_passes.cpp) take either kind of tag as this.
   k_particle_color_mask covers multiplied and tinted. In particle_system_set_tint, multiplied
   alone copies the first color. With tinted set, the system takes half the second color's RGB
   or, if multiplied is also set, the product of both colors' RGB. Both cases clear alpha.
   With neither flag the color stays unchanged. */
struct s_interface_definition
{
	union
	{
		dword flags;
		struct
		{
			unsigned long : 7;
			unsigned long uses_light_color : 1;
			unsigned long uses_surface_color : 1;
			unsigned long dies_at_rest : 1;
			unsigned long dies_on_surface : 1;
			unsigned long dies_on_fog_plane : 1;
			// Both interfaces expose this bit, but no caller tests it.
			unsigned long flag12 : 1;
			unsigned long : 1;
			unsigned long uses_first_material_variant : 1;
			unsigned long : 17;
		};
	};
};

/* Sprite geometry and texture coordinates as bounds or as x, y, width and height. */
union u_sprite_rectangle
{
	box2f bounds;
	real corner_and_size[k_sprite_rectangle_component_count];
};

/* The sprite interface reads the bitmap sequence, animated properties and effects from a 'prt3' tag. */
struct s_particle_tag_view : s_interface_definition
{
	word shader_variant;
	byte unknown06[2];
	short first_sequence;
	short sequence_count; /* Random selection treats values below one as one. */
	byte unknown0c[0x1c - 0xc];
	s_particle_property color;
	s_particle_property alpha;
	s_particle_property size;
	s_particle_property angle;  /* turns */
	s_particle_property frame;  /* 0 to 1 over the sequence */
	long impact_effect_group;
	long impact_effect_index; /* NONE for no impact effect. */
	long death_effect_group;
	long death_effect_index; /* NONE for no death effect. */
	long marker_name_count;
	long const *marker_names;
	long particle_system_count;
	s_effect_particle_system_definition *system_entries;
	long shader_count;
	long const *shaders;  /* The first s_material_shader_data supplies the template index and bitmap. */
	byte unknown94[4];
	dword input_mask;  /* the inputs that the properties need */
	u_sprite_rectangle quad;  /* these two with k_particle_fixed_quad_flag */
	box2f texture_bounds;
};

/* The model stores one span of triangle indices per mesh. */
struct s_particle_mesh_span
{
	byte unknown00[4];
	word first_index;
	word index_count;
};

/* A 'PRTM' tag supplies the meshes and their orientation to the model pass. */
struct s_particle_model_definition : s_interface_definition
{
	long orientation;  /* e_particle_model_orientation */
	byte unknown08[0x18 - 0x08];
	dword render_group_tag;
	long render_tag_index;
	s_particle_property scale_x;
	s_particle_property scale_y;
	s_particle_property scale_z;
	s_particle_property angle;  /* turns */
	long impact_effect_group;
	long impact_effect_index; /* NONE for no impact effect. */
	long death_effect_group;
	long death_effect_index; /* NONE for no death effect. */
	long marker_name_count;
	long const *marker_names;
	long particle_system_count;
	s_effect_particle_system_definition *system_entries;
	long span_count;
	s_particle_mesh_span *spans;  /* each particle shows one of them */
	byte unknown88[0x94 - 0x88];
	word *indices;
	byte unknown98[4];
	s_stream_description const *vertex_stream;
	s_geometry_block_info geometry;
	byte unknownc4[0xd8 - 0xc4];
	dword input_mask;  /* the inputs that the properties need */
};

/* The model pass needs only the template index, the first long of s_material_shader::data. */
struct s_particle_model_render_tag
{
	byte unknown00[0x24];
	long const *data;
};

CHECK_SIZE(s_interface_definition, 4);
CHECK_SIZE(s_particle_tag_view, 0xbc);
CHECK_OFFSET(s_particle_tag_view, shader_variant, 4);
CHECK_OFFSET(s_particle_tag_view, first_sequence, 8);
CHECK_OFFSET(s_particle_tag_view, sequence_count, 0xa);
CHECK_OFFSET(s_particle_tag_view, shader_count, 0x8c);
CHECK_OFFSET(s_particle_tag_view, input_mask, 0x98);
CHECK_OFFSET(s_particle_tag_view, color, 0x1c);
CHECK_OFFSET(s_particle_tag_view, size, 0x3c);
CHECK_OFFSET(s_particle_tag_view, impact_effect_group, 0x6c);
CHECK_OFFSET(s_particle_tag_view, quad, 0x9c);
CHECK_OFFSET(s_particle_tag_view, texture_bounds, 0xac);
CHECK_OFFSET(s_particle_tag_view, marker_name_count, 0x7c);
CHECK_OFFSET(s_particle_tag_view, shaders, 0x90);
CHECK_SIZE(s_particle_model_definition, 0xdc);
CHECK_OFFSET(s_particle_model_definition, orientation, 0x4);
CHECK_OFFSET(s_particle_model_definition, scale_x, 0x20);
CHECK_OFFSET(s_particle_model_definition, span_count, 0x80);
CHECK_OFFSET(s_particle_model_definition, indices, 0x94);
CHECK_OFFSET(s_particle_model_definition, vertex_stream, 0x9c);
CHECK_OFFSET(s_particle_model_definition, geometry, 0xa0);
CHECK_OFFSET(s_particle_model_definition, input_mask, 0xd8);
CHECK_SIZE(s_particle_model_render_tag, 0x28);
CHECK_OFFSET(s_particle_model_render_tag, data, 0x24);
CHECK_OFFSET(s_particle_model_definition, render_tag_index, 0x1c);
CHECK_OFFSET(s_particle_model_definition, system_entries, 0x7c);

#endif

/* These structures let geometry_material_get_bitmap follow a material's shader reference
   to the bitmap used for surface lighting. */
#ifndef GEOMETRY_MATERIALS_H
#define GEOMETRY_MATERIALS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "tag_function_data.h"

struct s_material_bitmap
{
	long bitmap_tag_index;
	union
	{
		short bitmap_index;
		long frame;  /* the whole of it, as the shader state takes it */
	};
	long detail_bias_bits;  /* the bits of a real */
};
CHECK_SIZE(s_material_bitmap, 0xc);
CHECK_OFFSET(s_material_bitmap, bitmap_tag_index, 0);
CHECK_OFFSET(s_material_bitmap, bitmap_index, 4);

/* The animated values of a group of passes. Each table holds ranges of the next one, packed like
   SHADER_RANGE_FIRST: a group has stages, a stage passes and a pass variants. */
#pragma pack(push, 2)
struct s_shader_animation_group
{
	dword stage_mask;
	word stage_range;
};
#pragma pack(pop)
CHECK_SIZE(s_shader_animation_group, 6);
CHECK_OFFSET(s_shader_animation_group, stage_range, 4);

/* The ranges of a variant in animated_targets, one for each kind of value */
struct s_shader_animated_value_ranges
{
	word texture_range;
	word render_state_range;
	word sampler_state_range;
	word pixel_color_range;
	word vertex_value_range;
};
CHECK_SIZE(s_shader_animated_value_ranges, 0xa);
CHECK_OFFSET(s_shader_animated_value_ranges, vertex_value_range, 8);

/* A curve over an input of the object. Input 0 is the time in periods. */
struct s_shader_animated_parameter
{
	long input_index;
	long range_index;
	real period;
	s_function_data function;
};
CHECK_SIZE(s_shader_animated_parameter, 0x14);
CHECK_OFFSET(s_shader_animated_parameter, function, 0xc);

/* The numbers of a texture that a curve can drive, in the order in which they lie in s_shader_texture_slot
   from frame on */
enum e_shader_texture_value
{
	_shader_texture_frame = 0,
	_shader_texture_scale_u,
	_shader_texture_scale_v,
	_shader_texture_scale_w,
	_shader_texture_offset_u,
	_shader_texture_offset_v,
	_shader_texture_offset_w,
	_shader_texture_rotation,
};

/* An animated parameter and, if it moves a texture, the number that it drives (e_shader_texture_value) */
struct s_shader_curve_reference
{
	short parameter_index;
	short texture_value;
};
CHECK_SIZE(s_shader_curve_reference, 4);

struct s_shader_value_target;

/* The values that a material gives to its shader. bitmap_index_table holds pairs: a place in bitmaps and the
   range in curve_ranges that animates that bitmap, either of which can be NONE. The first pair is the bitmap
   used for surface lighting. */
struct s_material_shader_data
{
	long template_index;
	long bitmap_count;
	s_material_bitmap *bitmaps;
	long color_count;
	dword *colors;
	long vertex_value_count;
	dword *vertex_values;  /* four numbers each */
	long animation_group_count;
	s_shader_animation_group *animation_groups;
	long animation_stage_count;
	word *animation_stages;
	long animation_pass_count;
	word *animation_passes;
	long animation_variant_count;
	s_shader_animated_value_ranges *animation_variants;
	long animated_parameter_count;
	s_shader_animated_parameter *animated_parameters;
	long curve_count;
	s_shader_curve_reference *curves;
	long curve_range_count;
	word *curve_ranges;
	long animated_target_count;
	s_shader_value_target *animated_targets;
	long bitmap_index_count;
	short *bitmap_index_table;
};
CHECK_SIZE(s_material_shader_data, 0x64);
CHECK_OFFSET(s_material_shader_data, template_index, 0);
CHECK_OFFSET(s_material_shader_data, bitmap_count, 4);
CHECK_OFFSET(s_material_shader_data, bitmaps, 0x8);
CHECK_OFFSET(s_material_shader_data, colors, 0x10);
CHECK_OFFSET(s_material_shader_data, vertex_values, 0x18);
CHECK_OFFSET(s_material_shader_data, animation_group_count, 0x1c);
CHECK_OFFSET(s_material_shader_data, animation_stages, 0x28);
CHECK_OFFSET(s_material_shader_data, animation_variants, 0x38);
CHECK_OFFSET(s_material_shader_data, animated_parameters, 0x40);
CHECK_OFFSET(s_material_shader_data, curves, 0x48);
CHECK_OFFSET(s_material_shader_data, curve_ranges, 0x50);
CHECK_OFFSET(s_material_shader_data, animated_targets, 0x58);
CHECK_OFFSET(s_material_shader_data, bitmap_index_table, 0x60);

/* The flags of a material that the renderer asks for. A compound material gets no baked light, and its bitmaps
   are asked for ahead. */
enum
{
	k_material_is_compound_flag = 1,
	k_material_draws_transparent_objects_flag = 4,
};

struct s_material_shader
{
	byte unknown00[4];
	long template_index;
	byte unknown08[0x16 - 8];
	union { word flags; byte low_flags; };
	byte unknown18[0x24 - 0x18];
	s_material_shader_data *data;
	byte unknown28[0x3c - 0x28];
	word detail_level;
	word secondary_color_mode;
	word material_switch;
	byte unknown42[2];
	real primary_light_scale;
	real ambient_light_boost;
};
CHECK_SIZE(s_material_shader, 0x4c);
CHECK_OFFSET(s_material_shader, template_index, 4);
CHECK_OFFSET(s_material_shader, flags, 0x16);
CHECK_OFFSET(s_material_shader, low_flags, 0x16);
CHECK_OFFSET(s_material_shader, data, 0x24);
CHECK_OFFSET(s_material_shader, detail_level, 0x3c);
CHECK_OFFSET(s_material_shader, secondary_color_mode, 0x3e);
CHECK_OFFSET(s_material_shader, material_switch, 0x40);
CHECK_OFFSET(s_material_shader, primary_light_scale, 0x44);
CHECK_OFFSET(s_material_shader, ambient_light_boost, 0x48);

struct s_shader_pass_tables;

enum { k_material_template_reads_screen_flag = 1 };  /* its transparent passes read a copy of the screen */

/* The template can request two textures drawn at separate stages. */
struct s_material_shader_template
{
	byte unknown00[0xe];
	byte flags;
	byte unknown0f[0x44 - 0xf];
	long first_shader;
	short first_mode;
	byte unknown4a[6];
	long second_shader;
	short second_mode;
	byte unknown56[6];
	s_shader_pass_tables *tables;
};
CHECK_SIZE(s_material_shader_template, 0x60);
CHECK_OFFSET(s_material_shader_template, flags, 0xe);
CHECK_OFFSET(s_material_shader_template, first_shader, 0x44);
CHECK_OFFSET(s_material_shader_template, first_mode, 0x48);
CHECK_OFFSET(s_material_shader_template, second_shader, 0x50);
CHECK_OFFSET(s_material_shader_template, second_mode, 0x54);
CHECK_OFFSET(s_material_shader_template, tables, 0x5c);

/* How a part is lit. The renderer leaves out parts of the types 0 and 5. */
enum e_geometry_part_type
{
	_geometry_part_not_drawn = 0,
	/* 1 to 3 take their light from the lightmap */
	_geometry_part_lightmapped_first = 1,
	_geometry_part_lightmapped_second = 2,
	_geometry_part_lightmapped_third = 3,
	_geometry_part_without_lightmap = 4,
	_geometry_part_not_drawn_without_lightmap = 5,
};

enum { k_geometry_part_is_list_flag = 8 };  /* its indices are a triangle list even where others are strips */

/* A part selects a material and a range of strip indices. Visibility is tracked per subpart. */
struct s_geometry_part_range
{
	word type;  /* e_geometry_part_type */
	byte low_flags;
	byte unknown03;
	short material_index;
	word first;
	word count;
	short first_subpart;
	short subpart_count;
	byte unknown0e[2];
	point3f position;
	byte unknown1c[0x2c - 0x1c];
	real sort_priority;
	byte unknown30[0x48 - 0x30];
};
CHECK_SIZE(s_geometry_part_range, 0x48);
CHECK_OFFSET(s_geometry_part_range, type, 0x0);
CHECK_OFFSET(s_geometry_part_range, material_index, 0x4);
CHECK_OFFSET(s_geometry_part_range, first, 0x6);
CHECK_OFFSET(s_geometry_part_range, count, 0x8);
CHECK_OFFSET(s_geometry_part_range, first_subpart, 0xa);
CHECK_OFFSET(s_geometry_part_range, subpart_count, 0xc);
CHECK_OFFSET(s_geometry_part_range, position, 0x10);
CHECK_OFFSET(s_geometry_part_range, sort_priority, 0x2c);

struct s_geometry_part_list
{
	long count;
	s_geometry_part_range *ranges;
};
CHECK_SIZE(s_geometry_part_list, 8);
CHECK_OFFSET(s_geometry_part_list, count, 0);
CHECK_OFFSET(s_geometry_part_list, ranges, 4);

struct s_material_shader_reference
{
	byte unknown00[0xc];
	long shader_tag_index;
	byte unknown10[0x1c - 0x10];
	byte breakable_surface_bit;
	byte unknown1d[3];
};
CHECK_SIZE(s_material_shader_reference, 0x20);
CHECK_OFFSET(s_material_shader_reference, shader_tag_index, 0xc);
CHECK_OFFSET(s_material_shader_reference, breakable_surface_bit, 0x1c);

/* For types 4 and 5, surface_lighting_sample_triangle skips the lightmap and returns success. It writes a
   fixed gray only when the caller requests a value. The type is the first word of a 0x48-byte part. */
bool __fastcall geometry_part_skips_lightmap(long type);

/* Finds the bitmap tag that the first bitmap index of the material's shader picks, or NONE. */
long __fastcall geometry_material_get_bitmap(s_material_shader_reference const *material);

#endif

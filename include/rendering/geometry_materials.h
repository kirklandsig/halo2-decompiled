/* Model and level geometry is split into parts by material. Each material selects a shader,
   its textures and the curves that animate them. Start with s_geometry_part_range near the
   end. Its material_index selects an s_material_shader_reference. Follow shader_tag_index
   to s_material_shader and its data pointer to s_material_shader_data. */

#ifndef GEOMETRY_MATERIALS_H
#define GEOMETRY_MATERIALS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "tag_function_data.h"

/* s_material_shader::flags. The renderer requests compound materials' bitmaps in advance and skips baked lighting
   for them. */
enum
{
	k_material_is_compound_flag = 1,
	k_material_draws_transparent_objects_flag = 4,
};

/* s_material_shader_template::flags. The transparent passes read a copy of the screen. */
enum { k_material_template_reads_screen_flag = 1 };

/* A lightmap stores lighting calculated in advance for a surface.
   The renderer leaves out parts of the types 0 and 5. */
enum e_geometry_part_type
{
	_geometry_part_not_drawn = 0,
	/* Types 1 to 3 take their light from the lightmap. The transparent pass in
	   render_model_draw_with_nodes skips type 1 but accepts types 2 and 3 at the part type test. */
	_geometry_part_lightmapped_first = 1,
	_geometry_part_lightmapped_second = 2,
	_geometry_part_lightmapped_third = 3,
	_geometry_part_without_lightmap = 4,
	_geometry_part_not_drawn_without_lightmap = 5,
};

/* s_geometry_part_range::low_flags. The part's indices are a triangle list even where others are strips. */
enum { k_geometry_part_is_list_flag = 8 };

/* Texture properties in the order the shader stores them, starting at the frame. */
enum e_shader_texture_value
{
	_shader_texture_frame = 0,
	_shader_texture_scale_u,
	_shader_texture_scale_v,
	_shader_texture_scale_w,
	_shader_texture_offset_u,
	_shader_texture_offset_v,
	_shader_texture_offset_w,
	_shader_texture_rotation,  /* Turns about the center of the texture. */
};

/* A texture selected by a material. The shader can animate its frame. */
struct s_material_bitmap
{
	long bitmap_tag_index;  /* NONE for an empty texture slot. */
	union
	{
		short bitmap_index;
		long bitmap_index_long;  /* The shader state reads all four bytes. */
	};
	long detail_bias_bits;  /* the bits of a real */
};
CHECK_SIZE(s_material_bitmap, 0xc);
CHECK_OFFSET(s_material_bitmap, bitmap_tag_index, 0);
CHECK_OFFSET(s_material_bitmap, bitmap_index, 4);

/* The shader stores packed ranges at each step from groups to stages, passes and variants.
   SHADER_RANGE_FIRST and SHADER_RANGE_COUNT unpack the start and length. */
#pragma pack(push, 2)
struct s_shader_animation_group
{
	dword stage_mask;
	word stage_range;
};
#pragma pack(pop)
CHECK_SIZE(s_shader_animation_group, 6);
CHECK_OFFSET(s_shader_animation_group, stage_range, 4);

/* A shader variant selects one range of animated targets for each kind of value. */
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

/* One curve that animates values of a material. input_name is the string handle of the object input
   that drives it. With input_name 0, frame time divided by the period drives it instead.
   Only periodic curves keep the whole cycles of that time. Other curves take the fractional part. */
struct s_shader_animated_parameter
{
	long input_name;
	long range_name;  /* Object input that blends the two ranges of a curve that has both. */
	real period;  /* Seconds per cycle for a time input. */
	s_function_data function;
};
CHECK_SIZE(s_shader_animated_parameter, 0x14);
CHECK_OFFSET(s_shader_animated_parameter, function, 0xc);

/* Each curve selects a parameter and, for textures, the property it drives. */
struct s_shader_curve_reference
{
	short parameter_index;
	short texture_value;
};
CHECK_SIZE(s_shader_curve_reference, 4);

struct s_shader_value_target;

/* Each pair in bitmap_index_table selects a bitmap and the range of curves that animate it. Either
   index can be NONE. Surface lighting uses the bitmap from the first pair. */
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

/* The shader tag pairs its template with the material values and lighting settings.
   s_particle_model_render_tag stops at data and reads only its first long. */
struct s_material_shader
{
	byte unknown00[4];
	long template_index;
	byte unknown08[0x16 - 8];
	union
	{
		word flags;
		byte low_flags;
	};
	byte unknown18[0x24 - 0x18];
	s_material_shader_data *data;
	byte unknown28[0x3c - 0x28];
	word detail_level;  /* e_material_detail_level in render_pass_states.h */
	/* A shader switch selects a part of the pixel shader program (shader_external_index_get).
	   secondary_color_mode is the value of switch 4. A nonzero value also lets the material use the second
	   color when the light and pass allow it. */
	word secondary_color_mode;
	word shader_switch_5;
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
CHECK_OFFSET(s_material_shader, shader_switch_5, 0x40);
CHECK_OFFSET(s_material_shader, primary_light_scale, 0x44);
CHECK_OFFSET(s_material_shader, ambient_light_boost, 0x48);

struct s_shader_pass_tables;

/* A template selects up to two shaders to supply textures to the material. Each mode
   chooses the render stage. NONE in first_shader or second_shader skips that shader.
   In shader_update_render_textures, the second shader's target has no levels to fill, so the
   renderer draws nothing into it. */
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

/* A geometry section groups indices into parts by material. Visibility is tracked per subpart. */
struct s_geometry_part_range
{
	word type;  /* e_geometry_part_type */
	byte low_flags;
	byte unknown03;
	short material_index;  /* Index in the model or level material array, or NONE for no material. */
	word first;  /* First index in the section. */
	word count;  /* Number of indices. */
	short first_subpart;
	short subpart_count;
	byte unknown0e[2];
	point3f position;
	byte unknown1c[0x2c - 0x1c];
	real detail_size_scale;  /* Scales projected size for pass selection. Nonpositive values count as 1. */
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
CHECK_OFFSET(s_geometry_part_range, detail_size_scale, 0x2c);

/* The parts of a loaded geometry section. */
struct s_geometry_part_list
{
	long count;
	s_geometry_part_range *ranges;
};
CHECK_SIZE(s_geometry_part_list, 8);
CHECK_OFFSET(s_geometry_part_list, count, 0);
CHECK_OFFSET(s_geometry_part_list, ranges, 4);

/* A model or level material links a part to its shader and any breakable surface. */
struct s_material_shader_reference
{
	byte unknown00[0xc];
	long shader_tag_index;  /* NONE for no shader. */
	byte unknown10[0x1c - 0x10];
	byte breakable_surface_bit;  /* 0xff for no breakable surface. */
	byte unknown1d[3];
};
CHECK_SIZE(s_material_shader_reference, 0x20);
CHECK_OFFSET(s_material_shader_reference, shader_tag_index, 0xc);
CHECK_OFFSET(s_material_shader_reference, breakable_surface_bit, 0x1c);

/* True only for the two part types without a lightmap. Unrecognized types use the lightmap. */
bool __fastcall geometry_part_skips_lightmap(long type);

/* Returns the first bitmap tag selected for surface lighting, or NONE if the material is null,
   has no shader or selects no bitmap. */
long __fastcall geometry_material_get_bitmap(s_material_shader_reference const *material);

#endif

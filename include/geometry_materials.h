/* These structures let geometry_material_get_bitmap follow a material's shader reference
   to the bitmap used for surface lighting. */
#ifndef GEOMETRY_MATERIALS_H
#define GEOMETRY_MATERIALS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

struct s_material_bitmap
{
	long bitmap_tag_index;
	byte unknown04[8];
};
CHECK_SIZE(s_material_bitmap, 0xc);

/* The first table entry selects a bitmap from the shader's array. NONE skips the lookup. */
struct s_material_shader_data
{
	byte unknown00[8];
	s_material_bitmap *bitmaps;
	byte unknown0c[0x60 - 0xc];
	short *bitmap_index_table;
};
CHECK_OFFSET(s_material_shader_data, bitmaps, 0x8);
CHECK_OFFSET(s_material_shader_data, bitmap_index_table, 0x60);

struct s_material_shader
{
	byte unknown00[0x24];
	s_material_shader_data *data;
};
CHECK_OFFSET(s_material_shader, data, 0x24);

/* A part selects a material and a range of strip indices. Visibility is tracked per subpart. */
struct s_geometry_part_range
{
	word type;
	byte unknown02[2];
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

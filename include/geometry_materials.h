/* These structures let geometry_material_get_bitmap follow a material's shader reference
   to the bitmap used for surface lighting. */
#ifndef GEOMETRY_MATERIALS_H
#define GEOMETRY_MATERIALS_H

#include <stddef.h>
#include "base_definitions.h"

struct s_material_bitmap
{
	long bitmap_tag_index;
	byte unknown04[8];
};
typedef char assert_material_bitmap_size[(sizeof(s_material_bitmap) == 0xc) ? 1 : -1];

/* The first table entry selects a bitmap from the shader's array. NONE skips the lookup. */
struct s_material_shader_data
{
	byte unknown00[8];
	s_material_bitmap *bitmaps;
	byte unknown0c[0x60 - 0xc];
	short *bitmap_index_table;
};
typedef char assert_material_shader_data_bitmaps[(offsetof(s_material_shader_data, bitmaps) == 0x8) ? 1 : -1];
typedef char assert_material_shader_data_indices[(offsetof(s_material_shader_data, bitmap_index_table) == 0x60) ? 1 : -1];

struct s_material_shader
{
	byte unknown00[0x24];
	s_material_shader_data *data;
};
typedef char assert_material_shader_data[(offsetof(s_material_shader, data) == 0x24) ? 1 : -1];

/* This covers only the start of a geometry material through its shader tag index.
   A whole material takes 0x20 bytes in the arrays that callers index. */
struct s_material_shader_reference
{
	byte unknown00[0xc];
	long shader_tag_index;
};
typedef char assert_13da30_owner_shader[(offsetof(s_material_shader_reference, shader_tag_index) == 0xc) ? 1 : -1];

/* For types 4 and 5, surface_lighting_sample_triangle skips the lightmap and returns success. It writes a
   fixed gray only when the caller requests a value. The type is the first word of a 0x48-byte part. */
bool __fastcall geometry_part_skips_lightmap(long type);

/* Finds the bitmap tag that the first bitmap index of the material's shader picks, or NONE. */
long __fastcall geometry_material_get_bitmap(s_material_shader_reference const *material);

#endif

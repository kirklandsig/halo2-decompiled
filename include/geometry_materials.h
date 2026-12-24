/* A geometry material and the parts of its shader tag that geometry_material_get_bitmap follows to find the
   material's bitmap. */
#ifndef GEOMETRY_MATERIALS_H
#define GEOMETRY_MATERIALS_H

#include <stddef.h>
#include "base_definitions.h"

/* An element of the shader's bitmap block. */
struct s_material_bitmap
{
	long bitmap_tag_index;
	byte unknown04[8];
};
typedef char assert_material_bitmap_size[(sizeof(s_material_bitmap) == 0xc) ? 1 : -1];

/* The shader's bitmaps and a table of indices into them. The first index picks the material's bitmap; it is
   NONE when the material has none. */
struct s_material_shader_data
{
	byte unknown00[8];
	s_material_bitmap *bitmaps;
	byte unknown0c[0x60 - 0xc];
	short *bitmap_index_table;
};
typedef char assert_material_shader_data_bitmaps[(offsetof(s_material_shader_data, bitmaps) == 0x8) ? 1 : -1];
typedef char assert_material_shader_data_indices[(offsetof(s_material_shader_data, bitmap_index_table) == 0x60) ? 1 : -1];

/* The part of a shader tag that is read here. */
struct s_material_shader
{
	byte unknown00[0x24];
	s_material_shader_data *data;
};
typedef char assert_material_shader_data[(offsetof(s_material_shader, data) == 0x24) ? 1 : -1];

/* The start of a geometry material, up to its shader tag. A whole material takes 0x20 bytes in the arrays
   that callers index. */
struct s_material_shader_reference
{
	byte unknown00[0xc];
	long shader_tag_index;
};
typedef char assert_13da30_owner_shader[(offsetof(s_material_shader_reference, shader_tag_index) == 0xc) ? 1 : -1];

#endif

/* A transform shape holds a reference to a child shape and places it with a 3 by 4 matrix. The first
   three columns give the axes and the fourth gives the position. */

#ifndef HAVOK_TRANSFORM_SHAPE_H
#define HAVOK_TRANSFORM_SHAPE_H

#include "havok_shape_base.h"
#include "havok_shape_extents.h"
#include "child_transform_sizes.h"
#include "havok_reference.h"
#include "layout_checks.h"
#include "havok_virtual_methods.h"
#include "port_differences.h"

/* havok_transform_type_create builds a shape from the user value, child pointer and four placement columns.
   havok_transform_type_create.cpp initializes the same record as s_havok_transform_shape_description
   with a zero user value, a null child and the identity transform.
   The caller must set child before construction because the constructor takes a reference to it.
   The export view in havok_transform_type_get_description.h names each column separately. */
struct s_havok_transform_shape_input : s_havok_shape_description_header
{
	c_havok_reference_counted *child;
	long alignment_padding[2];
	__m128 transform[k_havok_transform_column_count];
};

/* Releases the fixed-size block if construction fails. */
void __cdecl havok_child_transform_free(void *block);

/* A transform shape built from a description. The wrapper retains the child and copies the four placement
   columns from its description. c_child_transform in child_transform.h has the same layout but starts with
   the identity transform. Its destructor, reach and ray queries serve both classes. */
class c_havok_transform_shape : public c_havok_shape_base
{
public:
	/* This allocator tags the block but leaves the size unrecorded, so deletion passes the size of the class. */
	enum { block_category = k_child_transform_allocation_tag };
	enum { k_transform_shape_size = k_child_transform_block_size };

	static void *operator new(unsigned int size)
	{
		return g_havok_block_allocator->allocate_block(size, block_category);
	}
	static void __cdecl operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object, k_transform_shape_size, block_category);
	}

	c_havok_reference_counted *child;
	__m128 transform[k_havok_transform_column_count];

	c_havok_transform_shape(s_havok_transform_shape_input const &info);
	HAVOK_TRANSFORM_SHAPE_METHODS(c_havok_transform_shape)
};

CHECK_SIZE(c_havok_transform_shape, c_havok_transform_shape::k_transform_shape_size);
#endif

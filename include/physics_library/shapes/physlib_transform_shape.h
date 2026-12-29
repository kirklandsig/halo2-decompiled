/* A transform shape holds a reference to a child shape and places it with a 3 by 4 matrix. The first
   three columns give the axes and the fourth gives the position. */

#ifndef PHYSLIB_TRANSFORM_SHAPE_H
#define PHYSLIB_TRANSFORM_SHAPE_H

#include "physlib_shape_base.h"
#include "physlib_shape_extents.h"
#include "child_transform_sizes.h"
#include "physlib_reference.h"
#include "layout_checks.h"
#include "physlib_virtual_methods.h"
#include "port_differences.h"

/* physlib_transform_type_create builds a shape from the user value, child pointer and four placement columns.
   physlib_transform_type_create.cpp initializes the same record as s_physlib_transform_shape_description
   with a zero user value, a null child and the identity transform.
   The caller must set child before construction because the constructor takes a reference to it.
   The export view in physlib_transform_type_get_description.h names each column separately. */
struct s_physlib_transform_shape_input : s_physlib_shape_description_header
{
	c_physlib_reference_counted *child;
	long alignment_padding[2];
	__m128 transform[k_physlib_transform_column_count];
};

/* Releases the fixed-size block if construction fails. */
void __cdecl physlib_child_transform_free(void *block);

/* A transform shape built from a description. The wrapper retains the child and copies the four placement
   columns from its description. c_child_transform in child_transform.h has the same layout but starts with
   the identity transform. Its destructor, reach and ray queries serve both classes. */
class c_physlib_transform_shape : public c_physlib_shape_base
{
public:
	/* This allocator tags the block but leaves the size unrecorded, so deletion passes the size of the class. */
	enum { block_category = k_child_transform_allocation_tag };
	enum { k_transform_shape_size = k_child_transform_block_size };

	static void *operator new(unsigned int size)
	{
		return g_physlib_block_allocator->allocate_block(size, block_category);
	}
	static void __cdecl operator delete(void *object)
	{
		g_physlib_block_allocator->release_block(object, k_transform_shape_size, block_category);
	}

	c_physlib_reference_counted *child;
	__m128 transform[k_physlib_transform_column_count];

	c_physlib_transform_shape(s_physlib_transform_shape_input const &info);
	PHYSLIB_TRANSFORM_SHAPE_METHODS(c_physlib_transform_shape)
};

CHECK_SIZE(c_physlib_transform_shape, c_physlib_transform_shape::k_transform_shape_size);
#endif

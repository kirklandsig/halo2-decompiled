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

/* The factory builds a transform shape from the child pointer and four placement columns.
   s_havok_transform_shape_description starts with a null child and the identity transform.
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

/* The wrapper retains the child and copies the four placement columns from its description. */
class c_havok_transform_shape : public c_havok_shape_base
{
public:
	/* This allocator tags the block but leaves the size unrecorded. */
	enum allocation_category { block_category = k_child_transform_allocation_tag };
	enum { k_transform_shape_size = k_child_transform_block_size };

	static void *operator new(unsigned int size, allocation_category category = block_category)
	{
		return g_havok_block_allocator->allocate_block(size, category);
	}
	static void __cdecl operator delete(void *object, allocation_category)
	{
		havok_child_transform_free(object);
	}
	static void operator delete(void *object)
	{
		// This path reads size_and_flags without setting it during allocation or construction, as in the original.
		g_havok_block_allocator->release_block(object,
			PORT_OR_CONSOLE(k_transform_shape_size, ((c_havok_referenced_object *)object)->size_and_flags), block_category);
	}

	c_havok_reference_counted *child;
	__m128 transform[k_havok_transform_column_count];

	c_havok_transform_shape(s_havok_transform_shape_input const &info);
	HAVOK_TRANSFORM_SHAPE_METHODS(c_havok_transform_shape)
};

CHECK_SIZE(c_havok_transform_shape, c_havok_transform_shape::k_transform_shape_size);
#endif

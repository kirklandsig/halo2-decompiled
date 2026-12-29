/* Shape collections with a fixed local bounding box, including surfaces of a collision BSP (binary space
   partition tree). The collection builds each surface polygon in the caller's storage. */

#ifndef COUNTED_SHAPE_COLLECTION_H
#define COUNTED_SHAPE_COLLECTION_H

#include "collision_flags.h"
#include "physlib_shape_collection.h"
#include "counted_reference_objects.h"
#include "layout_checks.h"

struct s_bsp3d;
struct c_vertex_shape;
struct transform4x3f;

/* A vector of four components. c_physlib_level_surface_collection in physlib_bsp_rigid_body.h fills its
   center and half extents one component at a time.
   The fields are volatile to match the original's code. */
struct s_shape_four_values
{
	volatile real x;
	volatile real y;
	volatile real z;
	volatile real w;
};

/* A shape collection whose bounds come from one fixed local box and not from its children. */
struct bounded_shape_collection : c_physlib_shape_collection
{
	long user_value;
	union
	{
		long owner_address; /* the same word as a number, which nothing here reads */
		s_bsp3d *owner; /* collision BSP for a surface collection */
	};
	union
	{
		byte local_bounds[2 * sizeof(s_shape_four_values)];
		struct
		{
			s_shape_four_values center;
			s_shape_four_values extent; /* half the size along each axis */
		};
	};

	bounded_shape_collection() {}
	bounded_shape_collection(s_bsp3d *block) : user_value(0), owner(block) {}
	/* Transforms the box and grows it by expansion on each side. */
	virtual void get_bounds(__m128 const *matrix, real expansion, s_physlib_shape_collection_bounds *output) const;
	virtual long first_key() const = 0;
};

CHECK_SIZE(bounded_shape_collection, 0x30);

/* The surfaces of a collision BSP as the children of one shape, with the surface index as the key.
   k_collision_surface_excluded_flag (collision_flags.h) on the last surface leaves it out of the count and the
   key walk. The collection is built in a tag's own storage and belongs to the tag. */
struct c_bsp_surface_collection : bounded_shape_collection
{
	/* The references that a shape in a tag's storage starts with. The count is this high so that releases do not
	   bring it to zero (physlib_reference_remove). */
	enum { k_tag_shape_reference_count = 0x80 };

	/* The model tag whose materials the surfaces use, or NONE for the loaded level section (structure BSP).
	   The constructor leaves the value that is there already. */
	long material_model_index;

	c_bsp_surface_collection(s_bsp3d *block) : bounded_shape_collection(block)
	{
		reference_count = k_tag_shape_reference_count;
	}

	virtual long child_count();
	long get_count() const { return const_cast<c_bsp_surface_collection *>(this)->child_count(); }
	/* Returns 0 for a nonempty collection, or NONE. next_key returns the next surface index, or NONE
	   at the end of the walk or for NONE. */
	virtual long first_key() const;
	virtual dword next_key(dword index) const;
	/* Both builders return the polygon constructed in storage. The second also sets its user value
	   and transforms its vertices if matrix is supplied. */
	virtual void const *make_shape(dword index, void *storage) const;
	__declspec(noinline) c_vertex_shape *make_transformed_shape(long index, long user_data, void *storage,
		const transform4x3f *matrix);

	static void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block, ((c_bsp_surface_collection *)block)->size_and_flags,
			k_physlib_shape_memory_tag);
	}
};

#endif

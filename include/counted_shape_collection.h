/* Each collision BSP surface can provide a child shape. The collection builds its polygon in the caller's storage. */

#ifndef COUNTED_SHAPE_COLLECTION_H
#define COUNTED_SHAPE_COLLECTION_H

#include "havok_shape_collection.h"
#include "counted_reference_objects.h"
#include "layout_checks.h"

struct c_vertex_shape;
struct transform4x3f;

/* Each BSP surface occupies two 32-bit words. The second holds the flags and breakable surface index
   in its first two bytes and the material index in its last two. */
struct s_count_entry
{
	dword plane_and_first_edge;
	dword flags;
};

/* The collision BSP stores its surface count and the address of the surface array together. */
struct s_count_owner
{
	byte unknown00[0x28];
	long count;
	s_count_entry *entries;
};

/* The level collection fills its center and half extents one component at a time. */
struct s_shape_four_values
{
	volatile real x;
	volatile real y;
	volatile real z;
	volatile real w;
};

/* A fixed local box bounds the whole collection. */
struct bounded_shape_collection : c_havok_shape_collection
{
	long user_value;
	union
	{
		long field_c;
		s_count_owner *owner; /* collision BSP for a surface collection */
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
	bounded_shape_collection(s_count_owner *block) : user_value(0), owner(block) {}
	/* Transforms the box and grows it by expansion on each side. */
	virtual void get_bounds(__m128 const *matrix, real expansion, s_havok_shape_collection_bounds *output) const;
	virtual long first_key() const = 0;
};

CHECK_SIZE(bounded_shape_collection, 0x30);

/* A collision BSP uses surface indices as child keys. Bit 4 of the final surface flags excludes that
   surface from the count and the key walk. */
struct c_count_interface : bounded_shape_collection
{
	enum { k_tag_shape_reference_count = 0x80 };

	long shape_value; /* model tag index for material lookup, or NONE to use the structure BSP */

	c_count_interface(s_count_owner *block) : bounded_shape_collection(block)
	{
		reference_count = k_tag_shape_reference_count;
	}

	virtual long child_count();
	long get_count() const { return const_cast<c_count_interface *>(this)->child_count(); }
	/* The first key is zero for a nonempty collection. NONE marks the end of the walk. */
	virtual long first_key() const;
	virtual dword next_key(dword index) const;
	/* Both builders return the polygon constructed in storage. The second also sets its user value
	   and transforms its vertices if matrix is supplied. */
	virtual void const *make_shape(dword index, void *storage) const;
	__declspec(noinline) c_vertex_shape *make_transformed_shape(long index, long user_data, void *storage,
		const transform4x3f *matrix);

	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block, ((c_count_interface *)block)->size_and_flags,
			k_havok_shape_memory_tag);
	}
};

#endif

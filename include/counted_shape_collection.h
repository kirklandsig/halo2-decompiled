#ifndef COUNTED_SHAPE_COLLECTION_H
#define COUNTED_SHAPE_COLLECTION_H

#include "havok_shape_collection.h"

struct c_vertex_shape;
struct transform4x3f;

struct s_count_entry
{
	dword unknown0;
	dword flags;
};

struct s_count_owner
{
	byte unknown00[0x28];
	long count;
	s_count_entry *entries;
};


struct s_shape_four_values
{
	volatile real x, y, z, w;
};

// Both collections store two four-component bounds vectors at +0x10.
struct bounded_shape_collection : c_havok_shape_collection
{
	long user_value;
	union { long field_c; s_count_owner *owner; };
	union
	{
		byte local_bounds[0x20];
		struct { s_shape_four_values center; s_shape_four_values extent; };
	};

	bounded_shape_collection() {}
	bounded_shape_collection(s_count_owner *block) : user_value(0), owner(block) {}
	virtual void get_bounds(__m128 const *matrix, real expansion, s_havok_shape_collection_bounds *output) const;
	virtual long first_key() const = 0;
};

typedef char assert_bounded_shape_extent[sizeof(bounded_shape_collection) == 0x30 ? 1 : -1];

// The first shape built at collision_bsp_construct_shapes also retains its source at +0xc.
struct c_count_interface : bounded_shape_collection
{
	long shape_value;
	c_count_interface(s_count_owner *block) : bounded_shape_collection(block)
	{
		reference_count = 0x80;
	}

	virtual long child_count();
	long get_count() const { return const_cast<c_count_interface *>(this)->child_count(); }
	virtual long first_key() const;
	virtual dword next_key(dword index) const;
	virtual void const *make_shape(dword index, void *storage) const;
	__declspec(noinline) c_vertex_shape *make_transformed_shape(long index, long user_data, void *storage,
		const transform4x3f *matrix);

	static void operator delete(void *block)
	{
		g_havok_memory_allocator->allocate((long)block, ((c_count_interface *)block)->flags, 0x22);
	}
};

#endif

// @flags /O2 /GL- /GX
// The physics grows the penetration hull to find how deeply two shapes overlap. physlib_penetration_hull.h describes
// it. The hull releases three arrays: pointers to discarded faces for reuse (4 bytes each), triangular faces (80 bytes
// each) and vertices (32 bytes each). A set high bit in the capacity marks storage the array does not own, including
// storage embedded in the hull.
#include "physlib_referenced_objects.h"

enum
{
	k_physlib_hull_face_size = 0x50,
	k_physlib_hull_vertex_size = 0x20
};

struct s_physlib_hull_face_storage
{
	char bytes[k_physlib_hull_face_size];
};

struct s_physlib_hull_vertex_storage
{
	char bytes[k_physlib_hull_vertex_size];
};

struct s_physlib_hull_pointer_storage
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	~s_physlib_hull_pointer_storage()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(long), k_physlib_array_block_tag);
		}
	}
};

struct s_physlib_hull_face_allocation
{
	s_physlib_hull_face_storage *data;
	long size;
	unsigned long capacity_and_flags;

	~s_physlib_hull_face_allocation()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			void *block = data;
			g_physlib_block_allocator->release_block(block,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_hull_face_storage),
				k_physlib_array_block_tag);
		}
	}
};

// @retail 0x309900 destructor s_physlib_hull_face_allocation

struct s_physlib_hull_vertex_allocation
{
	s_physlib_hull_vertex_storage *data;
	long size;
	unsigned long capacity_and_flags;

	~s_physlib_hull_vertex_allocation()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			void *block = data;
			g_physlib_block_allocator->release_block(block,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_hull_vertex_storage),
				k_physlib_array_block_tag);
		}
	}
};

// This view of c_physlib_penetration_hull_storage has arrays with destructors to match the original's code.
#define c_physlib_penetration_hull_release_view c_physlib_penetration_hull_storage
class c_physlib_penetration_hull_release_view
{
public:
	float low;
	float high;
	s_physlib_hull_pointer_storage free_records;
	char embedded_free_pointers_and_padding[0x19c];
	s_physlib_hull_face_allocation faces;
	char embedded_faces_and_padding[0x1f44];
	s_physlib_hull_vertex_allocation vertices;

	~c_physlib_penetration_hull_release_view();
};
#undef c_physlib_penetration_hull_release_view

// Release the hull's owned arrays of face pointers, faces and vertices.
// Each member destructor checks ownership and releases its own array.
// @retail 0x309990
c_physlib_penetration_hull_storage::~c_physlib_penetration_hull_storage()
{
}

// @flags /O2 /GL- /GX
// The penetration hull releases its arrays of face pointers, triangular faces and vertices.
// Their entries occupy 4, 80 and 32 bytes respectively. A set high bit in the capacity marks
// storage that the array must leave in place.
#include "havok_referenced_objects.h"

struct s_havok_hull_face_storage
{
	char bytes[0x50];
};

struct s_havok_hull_vertex_storage
{
	char bytes[0x20];
};

struct s_havok_hull_pointer_storage
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	~s_havok_hull_pointer_storage()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(long), 0x12);
		}
	}
};

struct s_havok_hull_face_allocation
{
	s_havok_hull_face_storage *data;
	long size;
	unsigned long capacity_and_flags;

	~s_havok_hull_face_allocation()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			void *block = data;
			g_havok_block_allocator->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_hull_face_storage), 0x12);
		}
	}
};

// @retail 0x309900 destructor s_havok_hull_face_allocation

struct s_havok_hull_vertex_allocation
{
	s_havok_hull_vertex_storage *data;
	long size;
	unsigned long capacity_and_flags;

	~s_havok_hull_vertex_allocation()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			void *block = data;
			g_havok_block_allocator->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_hull_vertex_storage), 0x12);
		}
	}
};

class c_havok_penetration_hull_storage
{
public:
	long field_0;
	long field_4;
	s_havok_hull_pointer_storage face_pointers;
	char unknown14[0x19c];
	s_havok_hull_face_allocation faces;
	char unknown1bc[0x1f44];
	s_havok_hull_vertex_allocation vertices;

	~c_havok_penetration_hull_storage();
};

// The member destructors release each array independently.
// @retail 0x309990
c_havok_penetration_hull_storage::~c_havok_penetration_hull_storage()
{
}

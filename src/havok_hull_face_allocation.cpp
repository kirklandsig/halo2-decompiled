// @flags /O2 /GL-
// The penetration hull grows by joining a new vertex to each edge along the horizon.

#include <xmmintrin.h>
#include "havok_referenced_objects.h"

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_havok_hull_inline_face_capacity 100

enum
{
	k_havok_hull_face_size = 0x50,
	_havok_allocation_tag_array = 0x12
};

struct s_havok_hull_face_slot
{
	char bytes[k_havok_hull_face_size];
};

struct s_havok_hull_face_batch
{
	s_havok_hull_face_slot **data;
	long size;
};

class c_havok_hull_face_pool
{
public:
	long field_0;
	long field_4;
	s_havok_hull_face_slot **free_records;
	long free_count;
	char pad_10[0x1a0];
	s_havok_hull_face_slot *records;
	long used_count;

	void havok_hull_allocate_faces(s_havok_hull_face_batch *out, long count);
};

// The pool reuses discarded faces before taking unused slots from the face array.
// @retail 0x30a950
void c_havok_hull_face_pool::havok_hull_allocate_faces(s_havok_hull_face_batch *out, long count)
{
	long free_index = free_count - 1;
	while (count != 0)
	{
		if (free_index < 0)
		{
			break;
		}
		out->data[out->size] = free_records[free_index];
		out->size++;
		free_count--;
		count--;
		free_index--;
	}
	while (count > 0)
	{
		s_havok_hull_face_slot *block = records;
		long index = used_count;
		used_count = index + 1;
		out->data[out->size] = &block[index];
		out->size++;
		count--;
	}
}


struct s_havok_hull_half_edge;
struct s_havok_penetration_hull_face;

struct s_havok_hull_fan_vertex
{
	__m128 position;
	s_havok_hull_half_edge *horizon_edge;
	char unknown14[0xc];
};

struct s_havok_hull_fan_faces
{
	s_havok_penetration_hull_face **faces;
	int count;
};

class c_havok_penetration_hull
{
public:
	char unknown0[0x1b0];
	s_havok_penetration_hull_face *faces;
	int face_count;
	char unknown1b8[0x2100 - 0x1b8];
	s_havok_hull_fan_vertex *vertices;
	int vertex_count;

	int havok_hull_link_horizon_fan(s_havok_hull_fan_faces const *new_faces, void const *unused, s_havok_hull_half_edge *horizon, s_havok_hull_fan_vertex const *const *apex);
	int havok_hull_expand_with_vertex(long horizon_edge_count, s_havok_hull_half_edge *horizon, __m128 const *position);
};

// The temporary list holds up to 100 face pointers inline.
struct s_havok_hull_expansion_faces
{
	s_havok_penetration_hull_face **data;
	int size;
	long capacity_and_flags;
	s_havok_penetration_hull_face *embedded[k_havok_hull_inline_face_capacity];

	s_havok_hull_expansion_faces()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_havok_array_unowned_flag | k_havok_hull_inline_face_capacity;
	}
	~s_havok_hull_expansion_faces()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_penetration_hull_face *),
				_havok_allocation_tag_array);
		}
	}
};

// The face pool occupies the start of the hull object. The caller counts discarded faces
// as available slots when checking for room for one triangle per horizon edge.
// A failed link leaves the new vertex in the hull.
// @retail 0x30ae70
int c_havok_penetration_hull::havok_hull_expand_with_vertex(long horizon_edge_count, s_havok_hull_half_edge *horizon, __m128 const *position)
{
	int index = vertex_count++;
	s_havok_hull_fan_vertex &vertex = vertices[index];
	vertex.position = *position;
	vertex.horizon_edge = 0;
	s_havok_hull_fan_vertex const *apex = &vertex;
	{
		s_havok_hull_expansion_faces new_faces;
		((c_havok_hull_face_pool *)this)->havok_hull_allocate_faces((s_havok_hull_face_batch *)&new_faces, horizon_edge_count);
		return havok_hull_link_horizon_fan((s_havok_hull_fan_faces const *)&new_faces, (void const *)horizon_edge_count, horizon, &apex);
	}
}

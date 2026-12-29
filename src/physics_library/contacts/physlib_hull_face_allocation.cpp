// @flags /O2 /GL-
// Allocates faces for a new hull vertex and joins it to each edge along the horizon.
// The horizon is the loop of edges around the faces being replaced. The allocator reuses
// discarded faces before taking unused slots.
// The physics grows this hull of differences between points on two shapes to find how deeply they overlap.

#include "physlib_penetration_hull.h"
#include "physlib_referenced_objects.h"

#define k_physlib_hull_inline_face_capacity 100

enum
{
	k_physlib_hull_face_size = 0x50
};

// The bytes of one s_physlib_penetration_hull_face.
struct s_physlib_hull_face_slot
{
	char bytes[k_physlib_hull_face_size];
};

// The list of face pointers that an allocation adds to.
struct s_physlib_hull_face_batch
{
	s_physlib_hull_face_slot **data;
	long size;
};

// This view of c_physlib_penetration_hull_storage in physlib_penetration_hull.h ends before the vertices.
// It treats each face as 80 plain bytes. The allocator only hands out pointers and reads no field of a face.
class c_physlib_hull_face_pool
{
public:
	float low;
	float high;
	s_physlib_hull_face_slot **free_records;
	long free_count;
	char free_capacity_and_embedded_pointers[0x1a0];
	s_physlib_hull_face_slot *faces;
	long face_count; /* Includes discarded faces that wait in free_records. */

	void physlib_hull_allocate_faces(s_physlib_hull_face_batch *out, long count);
};

// Appends count faces to the batch, whose array has room for them.
// The pool reuses discarded faces before taking unused slots from the face array.
// @retail 0x30a950
void c_physlib_hull_face_pool::physlib_hull_allocate_faces(s_physlib_hull_face_batch *out, long count)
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
		s_physlib_hull_face_slot *block = faces;
		long index = face_count;
		face_count = index + 1;
		out->data[out->size] = &block[index];
		out->size++;
		count--;
	}
}

// The temporary list holds up to 100 face pointers inline.
struct s_physlib_hull_expansion_faces
{
	s_physlib_penetration_hull_face **data;
	int size;
	long capacity_and_flags;
	s_physlib_penetration_hull_face *embedded[k_physlib_hull_inline_face_capacity];

	s_physlib_hull_expansion_faces()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_physlib_array_unowned_flag | k_physlib_hull_inline_face_capacity;
	}
	~s_physlib_hull_expansion_faces()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_penetration_hull_face *),
				k_physlib_array_block_tag);
		}
	}
};

// Joins a new vertex to each horizon edge and returns zero on success.
// The caller checks for room for one vertex and one triangle per edge.
// Discarded faces count toward the available space. The temporary list must hold
// all the new face pointers. It has room for 100.
// A failed link returns a nonzero result and leaves the new vertex and allocated face slots in the hull.
// @retail 0x30ae70
int c_physlib_penetration_hull::physlib_hull_expand_with_vertex(long horizon_edge_count, s_physlib_hull_half_edge *horizon, __m128 const *position)
{
	int index = vertex_count++;
	s_physlib_hull_fan_vertex &vertex = vertices[index];
	vertex.position = *position;
	vertex.horizon_edge = 0;
	s_physlib_hull_fan_vertex const *apex = &vertex;
	{
		s_physlib_hull_expansion_faces new_faces;
		((c_physlib_hull_face_pool *)this)->physlib_hull_allocate_faces((s_physlib_hull_face_batch *)&new_faces, horizon_edge_count);
		return physlib_hull_link_horizon_fan((s_physlib_hull_fan_faces const *)&new_faces, (void const *)horizon_edge_count, horizon, &apex);
	}
}

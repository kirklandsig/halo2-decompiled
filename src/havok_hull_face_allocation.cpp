// @flags /O2 /GL-
// Havok (third-party physics library): allocating face records and extending a hull.

#include <xmmintrin.h>
#include "reference_counted_2d88a0.h"

struct record_30a950
{
	char bytes[0x50];
};

struct list_30a950
{
	record_30a950 **data;
	long size;
};

class pool_30a950
{
public:
	long field_0;
	long field_4;
	record_30a950 **free_records;
	long free_count;
	char pad_10[0x1a0];
	record_30a950 *records;
	long used_count;

	void function_30a950(list_30a950 *out, long count);
};

// @retail 0x30a950
void pool_30a950::function_30a950(list_30a950 *out, long count)
{
	long i = free_count - 1;
	while (count != 0)
	{
		if (i < 0)
		{
			break;
		}
		out->data[out->size] = free_records[i];
		out->size++;
		free_count--;
		count--;
		i--;
	}
	while (count > 0)
	{
		record_30a950 *block = records;
		long index = used_count;
		used_count = index + 1;
		out->data[out->size] = &block[index];
		out->size++;
		count--;
	}
}


struct edge_30aac0;
struct face_30aac0;

struct vertex_30ac50
{
	__m128 position;
	edge_30aac0 *horizon_edge;
	char unknown14[0xc];
};

struct face_list_30ac50
{
	face_30aac0 **faces;
	int count;
};

class class_30a810
{
public:
	char unknown0[0x1b0];
	face_30aac0 *faces;
	int face_count;
	char unknown1b8[0x2100 - 0x1b8];
	vertex_30ac50 *vertices;
	int vertex_count;

	int function_30ac50(face_list_30ac50 const *new_faces, void const *unused, edge_30aac0 *horizon, vertex_30ac50 const *const *apex);
	int function_30ae70(long count, edge_30aac0 *horizon, __m128 const *position);
};

// a list of faces that starts out in the room for 100 held inside it
struct new_faces_30ae70
{
	face_30aac0 **data;
	int size;
	long capacity_and_flags;
	face_30aac0 *embedded[100];

	new_faces_30ae70()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x80000064;
	}
	~new_faces_30ae70()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_memory_2d88a0->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(face_30aac0 *), 0x12);
		}
	}
};

// adds a vertex at the position, and a fan of new faces from it over the
// horizon; the object starts with the pool the faces come from
// @retail 0x30ae70
int class_30a810::function_30ae70(long count, edge_30aac0 *horizon, __m128 const *position)
{
	int index = vertex_count++;
	vertex_30ac50 &vertex = vertices[index];
	vertex.position = *position;
	vertex.horizon_edge = 0;
	vertex_30ac50 const *apex = &vertex;
	{
		new_faces_30ae70 new_faces;
		((pool_30a950 *)this)->function_30a950((list_30a950 *)&new_faces, count);
		return function_30ac50((face_list_30ac50 const *)&new_faces, (void const *)count, horizon, &apex);
	}
}

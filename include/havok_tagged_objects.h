// The broad phase stores grid entries and their index lists here. Physics entities
// return their blocks to the allocator using tag 0x28 and the size stored at byte offset 4.

#ifndef HAVOK_TAGGED_OBJECTS_H
#define HAVOK_TAGGED_OBJECTS_H
#include "havok_entity_registry.h"
#include "havok_referenced_objects.h"
#include "counted_reference_objects.h"

#include "havok_axis_sweep.h"

struct s_havok_entity_allocation_header;
void __cdecl havok_entity_free_block(s_havok_entity_allocation_header *block);

// The high bit of capacity tells the destructor to leave the index storage alone.
struct s_havok_sweep_grid_indices
{
	short *data;
	long size;
	unsigned long capacity;
	s_havok_sweep_grid_indices();
	~s_havok_sweep_grid_indices()
	{
		if ((capacity & 0x80000000) == 0)
		{
			long count = capacity & 0x7fffffff;
			short *block = data;
			c_havok_memory_allocator *allocator = g_havok_block_allocator;
			allocator->release_block(block, count * sizeof(short), 0x12);
		}
	}
};

inline s_havok_sweep_grid_indices::s_havok_sweep_grid_indices() : data(0), size(0), capacity(0x80000000) {}

// The low 16 bits of boundary_endpoint hold the endpoint ID and the high 16 bits hold its value.
struct s_havok_sweep_grid_entry
{
	long boundary_endpoint;
	s_havok_sweep_grid_indices values;
};

typedef c_havok_axis_sweep c_havok_world_broadphase;
typedef char assert_sweep_size[(sizeof(c_havok_axis_sweep) == 0x80) ? 1 : -1];

struct s_havok_body_description;

class c_havok_physics_entity
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x28, s_havok_entity_allocation_header, havok_entity_free_block)
	c_havok_physics_entity(s_havok_body_description const *description);
	virtual ~c_havok_physics_entity();
	ENTITY_REGISTRY_30BEB0
};

// The 0xe0-byte hull shape stores vertices in groups of four.
struct c_shape_arrays;
typedef c_shape_arrays s_havok_convex_hull_shape;

#endif

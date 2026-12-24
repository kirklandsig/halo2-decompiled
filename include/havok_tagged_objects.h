#ifndef HAVOK_TAGGED_OBJECTS_H
#define HAVOK_TAGGED_OBJECTS_H
// Havok (third-party physics library): objects whose destructors are not
// written yet, each giving its block back to the allocator with its own tag
// when deleted (the size of the block is the word at +4).
#include "havok_entity_registry.h"
#include "havok_referenced_objects.h"
#include "counted_reference_objects.h"

#include "havok_axis_sweep.h"

struct s_havok_entity_allocation_header;
void __cdecl havok_entity_free_block(s_havok_entity_allocation_header *block);

// The short array owned by a grid entry gives its block back when destroyed.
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

// an entry of the object's block: two 2-byte values and an array of them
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
	// built from a body's description (0x30beb0)
	c_havok_physics_entity(s_havok_body_description const *description);
	virtual ~c_havok_physics_entity();
	ENTITY_REGISTRY_30BEB0
};

// an object of 0xe0 bytes made from a source (0x2fdcf0 builds it)
struct c_shape_arrays;
typedef c_shape_arrays s_havok_convex_hull_shape;

#endif

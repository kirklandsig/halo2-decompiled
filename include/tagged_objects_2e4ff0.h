#ifndef TAGGED_OBJECTS_2E4FF0_H
#define TAGGED_OBJECTS_2E4FF0_H
// Havok (third-party physics library): objects whose destructors are not
// written yet, each giving its block back to the allocator with its own tag
// when deleted (the size of the block is the word at +4).
#include "entity_registry_30beb0.h"
#include "reference_counted_2d88a0.h"
#include "counted_reference_objects.h"

#include "axis_sweep_2e1090.h"

struct s_havok_entity_allocation_header;
void __cdecl havok_entity_free_block(s_havok_entity_allocation_header *block);

// The short array owned by a grid entry gives its block back when destroyed.
#define ARRAY_2E4FF0(name, type) \
	struct name \
	{ \
		type *data; \
		long size; \
		unsigned long capacity; \
		name(); \
		~name() \
		{ \
			if ((capacity & 0x80000000) == 0) \
			{ \
				long count = capacity & 0x7fffffff; \
				type *block = data; \
				c_havok_memory_allocator *allocator = g_memory_2d88a0; \
				allocator->release_block(block, count * sizeof(type), 0x12); \
			} \
		} \
	};

ARRAY_2E4FF0(shorts_2e4ff0, short)

inline shorts_2e4ff0::shorts_2e4ff0() : data(0), size(0), capacity(0x80000000) {}

// an entry of the object's block: two 2-byte values and an array of them
struct s_havok_sweep_grid_entry
{
	long field_0;
	shorts_2e4ff0 values;
};

typedef c_havok_axis_sweep class_2e4ff0;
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
typedef c_shape_arrays class_2fdcf0;

#endif

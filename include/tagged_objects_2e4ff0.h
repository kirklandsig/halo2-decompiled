#ifndef TAGGED_OBJECTS_2E4FF0_H
#define TAGGED_OBJECTS_2E4FF0_H
// Havok (third-party physics library): objects whose destructors are not
// written yet, each giving its block back to the allocator with its own tag
// when deleted (the size of the block is the word at +4).
#include "entity_registry_30beb0.h"
#include "reference_counted_2d88a0.h"
#include "unknown_0a9f20.h"

#include "axis_sweep_2e1090.h"

struct block_30c150;
void __cdecl function_30c150(block_30c150 *block);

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
				memory_2d88a0 *allocator = g_memory_2d88a0; \
				allocator->release_block(block, count * sizeof(type), 0x12); \
			} \
		} \
	};

ARRAY_2E4FF0(shorts_2e4ff0, short)

inline shorts_2e4ff0::shorts_2e4ff0() : data(0), size(0), capacity(0x80000000) {}

// an entry of the object's block: two 2-byte values and an array of them
struct entry_2e4ff0
{
	long field_0;
	shorts_2e4ff0 values;
};

typedef class_2e1090 class_2e4ff0;
typedef char assert_sweep_size[(sizeof(class_2e1090) == 0x80) ? 1 : -1];

struct s_311340;

class class_30bf50
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x28, block_30c150, function_30c150)
	// built from a body's description (0x30beb0)
	class_30bf50(s_311340 const *description);
	virtual ~class_30bf50();
	ENTITY_REGISTRY_30BEB0
};

// an object of 0xe0 bytes made from a source (0x2fdcf0 builds it)
struct c_shape_arrays;
typedef c_shape_arrays class_2fdcf0;

#endif

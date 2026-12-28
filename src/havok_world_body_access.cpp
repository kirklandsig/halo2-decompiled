// @flags /O2 /GL-
// Havok uses these accessors to anchor constraints, restore body motion, check collision pairs
// and find the listener that runs last after a simulation step.
// If entity construction fails, the release routine returns the memory to the game's allocator.
#include "globals.h"
#include "havok_entity_registry.h"
#include "havok_world.h"
#include "havok_world_body_access.h"

struct s_havok_entity_allocation_header
{
	long unknown0;
	unsigned short size;
};

// Frees the entity's block through the game allocator using its stored size and allocation tag 0x28.
// @retail 0x30c150
void __cdecl havok_entity_free_block(s_havok_entity_allocation_header *block)
{
	g_havok_memory_allocator->release_block((long)block, block->size, k_havok_entity_allocation_tag);
}

// Returns the world's fixed body without taking a reference.
// A constraint that connects a body to the world uses this body as its other endpoint.
// @retail 0x30c170
unsigned char *__fastcall havok_world_get_fixed_body(hkWorld *world)
{
	return (unsigned char *)((c_havok_world *)world)->fixed_body;
}

// Returns the saved dynamic motion on a motion object or the final post-simulation listener
// on a world. Both objects store these addresses at the same offset.
// @retail 0x30c180
long s_havok_saved_motion_slot::havok_get_saved_dynamic_motion() const
{
	return saved_dynamic_motion;
}

// Returns the filter that selects pairs for a search for the time of first contact.
// When an island wakes, its listener asks this filter about pairs whose collision agents it has rebuilt.
// The world's separate collision filter decides first whether a pair gets an agent at all.
// @retail 0x30c190
c_havok_body_pair_filter *c_havok_collision_world_view::first_contact_filter()
{
	return body_pair_filter;
}

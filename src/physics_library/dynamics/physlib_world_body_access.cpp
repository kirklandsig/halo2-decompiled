// @flags /O2 /GL-
// These accessors return the world's fixed body, a body's saved motion, the final post-simulation
// listener and the filter for first contact searches.
// The release routine returns an entity's memory to the game's allocator.
#include "globals.h"
#include "physlib_entity_registry.h"
#include "physlib_world.h"
#include "physlib_world_body_access.h"

struct s_physlib_entity_allocation_header
{
	long unknown0;
	unsigned short size;
};

// The entity's operator delete from PHYSLIB_REFERENCED_NEW releases the block the same way,
// with its stored size and tag 0x28. It runs on deletion or if construction fails.
// @retail 0x30c150
void __cdecl physlib_entity_free_block(s_physlib_entity_allocation_header *block)
{
	g_physlib_memory_allocator->release_block((long)block, block->size, k_physlib_entity_allocation_tag);
}

// Returns the world's fixed body without taking a reference.
// A constraint that connects a body to the world uses this body as its other endpoint.
// @retail 0x30c170
unsigned char *__fastcall physlib_world_get_fixed_body(c_physlib_game_world *world)
{
	return (unsigned char *)((c_physlib_world *)world)->fixed_body;
}

// Returns the saved dynamic motion on a motion object or the final post-simulation listener
// on a world. Both objects store these addresses at the same offset.
// @retail 0x30c180
long s_physlib_saved_motion_slot::physlib_get_saved_dynamic_motion() const
{
	return saved_dynamic_motion;
}

// Returns the filter that selects pairs for a search for a time when their contacts pass the separation test.
// When an island wakes, its listener asks this filter about rebuilt pairs only if the agent has a contact
// manager and at least one body is neither fixed nor keyframed.
// The world's separate collision filter can veto the pair before the listener tries to create an agent.
// @retail 0x30c190
c_physlib_body_pair_filter *c_physlib_collision_world_view::first_contact_filter()
{
	return body_pair_filter;
}

// @flags /O2 /GL-
// Havok uses these accessors to anchor constraints, restore body motion and check collision pairs.
// If entity construction fails, the release routine returns the memory to the game's allocator.
#include "globals.h"
#include "havok_world_body_access.h"

struct s_havok_entity_allocation_header
{
    long unknown0;
    unsigned short size;
};

// Allocator slot 5, named allocate here, releases the block using its 16-bit size and entity tag 0x28.
// @retail 0x30c150
void __cdecl havok_entity_free_block(s_havok_entity_allocation_header *block)
{
    g_havok_memory_allocator->allocate((long)block, block->size, 0x28);
}

class hkWorld;

struct s_havok_fixed_body_world
{
    char unknown0[0x38];
    unsigned char *fixed_body;
};

// A constraint that connects a body to the world uses this fixed body as its other endpoint.
// @retail 0x30c170
unsigned char *__fastcall havok_world_get_fixed_body(hkWorld *world)
{
    return ((s_havok_fixed_body_world *)world)->fixed_body;
}

struct s_havok_saved_motion_slot
{
    char unknown0[0xc0];
    long saved_dynamic_motion;

    long havok_get_saved_dynamic_motion() const;
};

// The world stores its final post-simulation listener at the same offset as a motion object's
// saved dynamic motion. Both use this accessor.
// @retail 0x30c180
long s_havok_saved_motion_slot::havok_get_saved_dynamic_motion() const
{
    return saved_dynamic_motion;
}

class c_havok_body_pair_filter;
struct s_havok_agent_dispatcher;
struct s_havok_pair_filter_view;

class c_havok_collision_world_view
{
public:
    c_havok_body_pair_filter *filter();
    char unknown00[0xcc];
    s_havok_agent_dispatcher *dispatch;
    s_havok_pair_filter_view *filter_object;
    char unknown_d4[0x250 - 0xd4];
    c_havok_body_pair_filter *body_pair_filter;
};

// When an island wakes, its listener uses dispatch and filter_object to build collision pairs.
// This separate filter decides which pairs need a search for the time of first contact.
// @retail 0x30c190
c_havok_body_pair_filter *c_havok_collision_world_view::filter()
{
    return body_pair_filter;
}

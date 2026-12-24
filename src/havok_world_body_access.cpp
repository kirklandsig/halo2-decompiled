// @flags /O2 /GL-
// Havok (third-party physics library): returns a block to the game's
// allocator (g_havok_memory_allocator, slot 5) with its 16-bit size and the pool tag 0x28.
#include "globals.h"

struct s_havok_entity_allocation_header
{
    long unknown0;
    unsigned short size;
};

// Returns an entity block to the allocator using the allocation size stored in its header.
// @retail 0x30c150
void __cdecl havok_entity_free_block(s_havok_entity_allocation_header *block)
{
    g_havok_memory_allocator->allocate((long)block, block->size, 0x28);
}

// Three field accessors. The game code calls the first as a fastcall free
// function on the world object (hkWorld is the name it already uses).
class hkWorld;

struct s_havok_fixed_body_world
{
    char unknown0[0x38];
    unsigned char *fixed_body;
};

// Returns the fixed rigid body used when a constraint connects a body to the world.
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

// Returns the saved dynamic motion on a motion object or the last post-simulation listener on a world.
// @retail 0x30c180
long s_havok_saved_motion_slot::havok_get_saved_dynamic_motion() const
{
    return saved_dynamic_motion;
}

// The game code that calls this (src/havok_collision_listeners.cpp) reads the two
// fields at 0xcc and 0xd0 of the same object.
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

// @retail 0x30c190
c_havok_body_pair_filter *c_havok_collision_world_view::filter()
{
    return body_pair_filter;
}

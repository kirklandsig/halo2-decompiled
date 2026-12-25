#ifndef OBSERVED_QUERY_VOLUME_H
#define OBSERVED_QUERY_VOLUME_H
// Havok (third-party physics library): the base of the volumes that contact queries add to the physics world.
// It owns a shape and a list of listeners; when it is destroyed it tells each listener still registered, from
// the last to the first.
#include "havok_shape_owner.h"

// told when a volume it is registered with is destroyed
class c_havok_volume_destruction_listener
{
public:
	virtual void object_destroyed(c_reference_object *object) = 0;
};

// Arrays of 4-byte elements that give their block back when destroyed. The top bit of capacity_and_flags says
// that the array does not own its block; the other bits are the capacity.
#define HAVOK_VOLUME_ARRAY(name, type) \
	struct name \
	{ \
		type *data; \
		long size; \
		long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(0x80000000) {} \
		~name() \
		{ \
			if ((capacity_and_flags & 0x80000000) == 0) \
			{ \
				type *block = data; \
				g_havok_block_allocator->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(type), 0x12); \
			} \
		} \
	}

HAVOK_VOLUME_ARRAY(havok_volume_words, long);
HAVOK_VOLUME_ARRAY(havok_volume_listeners, c_havok_volume_destruction_listener *);

class c_havok_observed_query_volume : public c_havok_world_shape_owner
{
public:
	__forceinline c_havok_observed_query_volume() { collidable.owner = this; }

	havok_volume_words words;
	havok_volume_listeners listeners;

	virtual ~c_havok_observed_query_volume();
	virtual void *get_type_descriptor();
#if GAME_BUILD
	// The physics world calls every volume through these methods, so the whole game needs them. They are in
	// the original's table at 0x4137a4 too.
	virtual long kind() = 0;
	virtual void get_bounds(__m128 *out) const = 0;
	virtual void add_body(void *body, bool check) = 0;
	virtual void remove_body(void *body) = 0;
	virtual void slot_9();
#endif

	HAVOK_REFERENCED_NEW(0x2c)
};

#endif

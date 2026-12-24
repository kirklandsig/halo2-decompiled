#ifndef OBSERVED_QUERY_VOLUME_H
#define OBSERVED_QUERY_VOLUME_H
// Havok (third-party physics library): an object over 0x30b3a0's with an
// array of words and an array of listeners; destroying it tells each listener
// still registered, from the last to the first (destructor 0x315950,
// deleting destructor 0x30b450).
#include "havok_shape_owner.h"

class c_havok_volume_destruction_listener
{
public:
	virtual void object_destroyed(c_reference_object *object) = 0;
};

// arrays of 4-byte elements that give their blocks back when destroyed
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
	virtual void *v3();
#if GAME_BUILD
	// The world calls every volume through these slots (retail's table
	// 0x4137a4), so the whole game needs them; the checker's view of this
	// base has the destructor's alone.
	virtual long kind() = 0;
	virtual void get_bounds(__m128 *out) const = 0;
	virtual void add_body(void *body, bool check) = 0;
	virtual void remove_body(void *body) = 0;
	virtual void slot_9();
#endif

	REFERENCED_NEW_2D88A0(0x2c)
};

#endif

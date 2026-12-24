#ifndef LISTENED_OBJECT_315950_H
#define LISTENED_OBJECT_315950_H
// Havok (third-party physics library): an object over 0x30b3a0's with an
// array of words and an array of listeners; destroying it tells each listener
// still registered, from the last to the first (destructor 0x315950,
// deleting destructor 0x30b450).
#include "reference_holder_30b3a0.h"

class listener_315950
{
public:
	virtual void object_destroyed(c_reference_a9f20 *object) = 0;
};

// arrays of 4-byte elements that give their blocks back when destroyed
#define WORDS_315950(name, type) \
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
				g_memory_2d88a0->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(type), 0x12); \
			} \
		} \
	}

WORDS_315950(words_315950, long);
WORDS_315950(listeners_315950, listener_315950 *);

class class_315950 : public class_30b3a0
{
public:
	__forceinline class_315950() { collidable.owner = this; }

	words_315950 words;
	listeners_315950 listeners;

	virtual ~class_315950();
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

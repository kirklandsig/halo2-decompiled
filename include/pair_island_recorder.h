#ifndef PAIR_ISLAND_RECORDER_H
#define PAIR_ISLAND_RECORDER_H
// Havok (third-party physics library): a handler the dispatcher tells of the
// pairs it runs, which notes the groups those pairs reach in an array with
// room for four on the object itself.
#include "havok_referenced_objects.h"
#include "havok_pair_recorder.h"

// the handler's interface: a table only (its destructor is 0x30c0e0's)
class c_havok_broadphase_pair_listener
{
public:
	virtual ~c_havok_broadphase_pair_listener() {}

	// gives back the size of the interface alone, whatever the object's
	static void operator delete(void *block)
	{
		g_havok_block_allocator->release_block(block, sizeof(c_havok_broadphase_pair_listener), 0x1c);
	}
	virtual void slot_1(void const *pair) = 0;
	virtual void slot_2(void const *pair) = 0;
};

struct s_havok_island_pending_additions;

struct s_havok_recorded_island_array
{
	s_havok_island_pending_additions **data;
	long size;
	unsigned long capacity_and_flags;

	~s_havok_recorded_island_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_island_pending_additions *), 0x12);
		}
	}
};

class __declspec(novtable) c_havok_island_recorder_storage : public c_havok_broadphase_pair_listener
{
public:
	void *body;
	s_havok_recorded_island_array values;
	s_havok_island_pending_additions *storage[4];

	virtual ~c_havok_island_recorder_storage();
	c_havok_island_recorder_storage() {}
};

class c_havok_pair_island_recorder : public c_havok_island_recorder_storage
{
public:
	c_havok_pair_island_recorder(void *body_)
	{
		values.data = storage;
		values.size = 0;
		values.capacity_and_flags = 0x80000004;
		body = body_;
	}
	// the pairs a dispatcher adds and removes (0x30dad0, 0x30dba0)
	virtual void slot_1(void const *pair);
	virtual void slot_2(void const *pair);

};

#endif

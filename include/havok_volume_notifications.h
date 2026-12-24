// The broad phase reports the start and end of each overlap to every query volume (type 2) in the pair.
// When two volumes overlap, each receives a callback with the other body.
#ifndef HAVOK_VOLUME_NOTIFICATIONS_H
#define HAVOK_VOLUME_NOTIFICATIONS_H
#include "pair_island_recorder.h"

// This flag requests a duplicate check before a volume adds a body. The notifier passes false for new pairs.
struct s_havok_overlap_check_flag
{
	bool value;

	s_havok_overlap_check_flag(bool value_)
	{
		value = value_;
	}

	s_havok_overlap_check_flag(s_havok_overlap_check_flag const &other)
	{
		value = other.value;
	}
};

class c_havok_volume_pair_body;

class c_havok_volume_overlap_receiver
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void pair_added(c_havok_volume_pair_body *other, s_havok_overlap_check_flag flag) {}
	virtual void pair_removed(c_havok_volume_pair_body *other) {}
};

struct s_havok_overlap_body_header
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

struct s_havok_overlap_pair_endpoint
{
	long field_0;
	long field_4;
	long type;
	long field_c;
};

// Each pair points to the endpoints embedded in the two bodies. The notifier uses these pointers
// to recover the bodies and find the volume handlers.
class c_havok_volume_pair_body : public s_havok_overlap_body_header, public s_havok_overlap_pair_endpoint
{
public:
	c_havok_volume_overlap_receiver *handler;
};

struct s_havok_volume_overlap_pair
{
	s_havok_overlap_pair_endpoint *a;
	s_havok_overlap_pair_endpoint *b;
};

class c_havok_volume_pair_notifier : public c_havok_broadphase_pair_listener
{
public:
	// The world allocates this four-byte handler with tag 0x1c.
	static void *operator new(unsigned int size)
	{
		return g_havok_block_allocator->allocate_block(size, 0x1c);
	}
	virtual ~c_havok_volume_pair_notifier();

	// The broad phase calls slot_1 when an overlap begins and slot_2 when it ends.
	virtual void slot_1(void const *pair);
	virtual void slot_2(void const *pair);
};

#endif

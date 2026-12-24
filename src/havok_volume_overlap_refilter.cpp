// @flags /O2 /GL- /GX
// Havok (third-party physics library): bringing an object's overlaps up to
// date: the broad phase lists the pairs its bounding box touches; each other
// object the filter accepts is added to the object (and to the object's
// listener when it has one of kind 2), each one it rejects is removed the
// same way.
#include "stack_array_30d740.h"
#include "growable_array_2d91d0.h"

// a flag passed by value
struct s_havok_overlap_notify_flag
{
	bool value;

	s_havok_overlap_notify_flag(bool value_)
	{
		value = value_;
	}
};

struct s_havok_overlap_filter_result
{
	bool value;
};

class c_havok_overlap_collidable;

struct s_havok_overlap_query_bounds
{
	__m128 minimum;
	__m128 maximum;
};


class c_havok_volume_overlap_listener
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void bounding_box(s_havok_overlap_query_bounds *box) {}
	virtual void add_overlap(c_havok_overlap_collidable *other, s_havok_overlap_notify_flag flag) {}
	virtual void remove_overlap(c_havok_overlap_collidable *other) {}
	virtual void overlaps_changed() {}
};

// the part the broad phase keeps
struct s_havok_broadphase_overlap_entry
{
	char unknown0[8];
	long kind;
	char unknownc[4];
	c_havok_volume_overlap_listener *listener;
};

struct s_havok_overlap_body_prefix
{
	char unknown0[0x10];
};

class c_havok_overlap_collidable : public s_havok_overlap_body_prefix, public s_havok_broadphase_overlap_entry
{
};

// an object, listening to its own overlaps
class c_havok_overlap_query_volume : public c_havok_volume_overlap_listener
{
public:
	char unknown4[8];
	c_havok_overlap_collidable collidable;
};

class c_havok_broad_phase_query
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void query(s_havok_overlap_query_bounds const *box, s_havok_stack_pair_array *pairs) {}
};

class c_havok_volume_overlap_filter
{
public:
	virtual s_havok_overlap_filter_result accept(c_havok_overlap_collidable const *first, c_havok_overlap_collidable const *second) { s_havok_overlap_filter_result result = {false}; return result; }
};

// an array of objects, owning no storage until it grows
struct s_havok_overlap_candidate_array
{
	ELEMENTS_2D91D0_MEMBERS(c_havok_overlap_collidable *)

	s_havok_overlap_candidate_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_overlap_candidate_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(c_havok_overlap_collidable *), 0x12);
		}
	}
	void append(c_havok_overlap_collidable *value)
	{
		if (size == (capacity_and_flags & 0x7fffffff))
		{
			havok_array_double_capacity(this, sizeof(c_havok_overlap_collidable *));
		}
		data[size] = value;
		size++;
	}
};

struct s_havok_volume_filter_owner
{
	char unknown0[8];
	c_havok_volume_overlap_filter filter;
};

class c_havok_volume_refilter
{
public:
	char unknown0[0xc4];
	c_havok_broad_phase_query *broad_phase;
	char unknownc8[0xd0 - 0xc8];
	s_havok_volume_filter_owner *filter_owner;
	char unknownd4[0x234 - 0xd4];
	long pair_capacity;

	void havok_world_refilter_volume_overlaps(c_havok_overlap_query_volume *object, s_havok_overlap_notify_flag notify);
};

// Preserve the separate handle reads observed before the self test, for the
// filter arguments, and after the filter callback. The pair array may change
// during that callback, so callers select its current element each time.
// This is a local-array-element volatile, not the caller's own parameter.
// It gives the 667-byte 0x30dce0 match and requires the requested maintainer ruling.
static inline s_havok_broadphase_overlap_entry *read_overlap_handle(long const &value)
{
	return *(s_havok_broadphase_overlap_entry *const volatile *)&value;
}

// Queries the volume bounds, removes rejected overlaps and adds the pairs accepted by the world filter.
// @retail 0x30dce0
void c_havok_volume_refilter::havok_world_refilter_volume_overlaps(c_havok_overlap_query_volume *object, s_havok_overlap_notify_flag notify)
{
	s_havok_stack_pair_array pairs(pair_capacity);
	s_havok_overlap_query_bounds box;
	object->bounding_box(&box);
	broad_phase->query(&box, &pairs);
	s_havok_overlap_candidate_array added;
	s_havok_overlap_candidate_array removed;

	for (int i = 0; i < pairs.size; i++)
	{
		c_havok_overlap_collidable *own = &object->collidable;
		if (read_overlap_handle(pairs.data[i].second) != own)
		{
			if (filter_owner->filter.accept(own, static_cast<c_havok_overlap_collidable *>(read_overlap_handle(pairs.data[i].second))).value)
			{
				added.append(static_cast<c_havok_overlap_collidable *>(read_overlap_handle(pairs.data[i].second)));
			}
			else
			{
				removed.append(static_cast<c_havok_overlap_collidable *>(read_overlap_handle(pairs.data[i].second)));
			}
		}
	}
	if (removed.size != 0)
	{
		for (int i = 0; i < removed.size; i++)
		{
			object->remove_overlap(removed[i]);
			if (removed[i]->kind == 2)
			{
				removed[i]->listener->remove_overlap(&object->collidable);
			}
		}
	}
	if (notify.value)
	{
		object->overlaps_changed();
	}
	if (added.size != 0)
	{
		for (int i = 0; i < added.size; i++)
		{
			object->add_overlap(added[i], true);
			if (added[i]->kind == 2)
			{
				added[i]->listener->add_overlap(&object->collidable, true);
			}
		}
	}
}

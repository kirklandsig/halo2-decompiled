// @flags /O2 /GL- /GX
// A change to the world's collision filter can affect a query volume even when nothing moves.
// The broad phase finds bodies whose bounds overlap the volume. The volume removes rejected
// bodies and asks its listeners whether to admit those that pass the filter.
#include "havok_shape_owner.h"
#include "havok_stack_arrays.h"
#include "havok_growable_array.h"
#include "havok_volume_notifications.h"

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
	virtual void add_overlap(c_havok_overlap_collidable *other, s_havok_refilter_flag check_duplicates) {}
	virtual void remove_overlap(c_havok_overlap_collidable *other) {}
	virtual void overlaps_changed() {}
};

// The broad phase returns a handle embedded in the collidable. Kind 2 identifies another
// query volume, which also needs to update its own overlap list.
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

// The volume handles overlap events for its own collidable.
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

// The high bit of the capacity marks storage the array does not own.
// The first append allocates a block with tag 0x12.
struct s_havok_overlap_candidate_array
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(c_havok_overlap_collidable *)

	s_havok_overlap_candidate_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_overlap_candidate_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(c_havok_overlap_collidable *),
				k_havok_array_block_tag);
		}
	}
	void append(c_havok_overlap_collidable *value)
	{
		if (size == (capacity_and_flags & k_havok_array_capacity_mask))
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
	// The bounds query uses the world's full pair capacity at 0x234.
	// Bounds updates use the smaller capacity at 0x238.
	long pair_capacity;

	void havok_world_refilter_volume_overlaps(c_havok_overlap_query_volume *object, s_havok_refilter_flag notify);
};

// The volatile access keeps the handle reads separate to match the original's code.
static inline s_havok_broadphase_overlap_entry *read_overlap_handle(long const &value)
{
	return *(s_havok_broadphase_overlap_entry *const volatile *)&value;
}

// If requested, overlaps_changed runs between removals and additions, even when the query finds no pairs.
// Additions check for duplicates because the volume may already contain an accepted body.
// @retail 0x30dce0
void c_havok_volume_refilter::havok_world_refilter_volume_overlaps(c_havok_overlap_query_volume *object, s_havok_refilter_flag notify)
{
	s_havok_stack_pair_array pairs(pair_capacity);
	s_havok_overlap_query_bounds box;
	object->bounding_box(&box);
	broad_phase->query(&box, &pairs);
	s_havok_overlap_candidate_array accepted;
	s_havok_overlap_candidate_array rejected;

	// A bounds query leaves the first handle null. The second identifies the body found,
	// which can be the volume itself. Finish filtering before calling any listeners.
	for (int i = 0; i < pairs.size; i++)
	{
		c_havok_overlap_collidable *own = &object->collidable;
		if (read_overlap_handle(pairs.data[i].second) != own)
		{
			if (filter_owner->filter.accept(own,
				static_cast<c_havok_overlap_collidable *>(read_overlap_handle(pairs.data[i].second))).value)
			{
				accepted.append(static_cast<c_havok_overlap_collidable *>(read_overlap_handle(pairs.data[i].second)));
			}
			else
			{
				rejected.append(static_cast<c_havok_overlap_collidable *>(read_overlap_handle(pairs.data[i].second)));
			}
		}
	}
	if (rejected.size != 0)
	{
		for (int i = 0; i < rejected.size; i++)
		{
			object->remove_overlap(rejected[i]);
			if (rejected[i]->kind == k_havok_broadphase_volume_kind)
			{
				rejected[i]->listener->remove_overlap(&object->collidable);
			}
		}
	}
	if (notify.value)
	{
		object->overlaps_changed();
	}
	if (accepted.size != 0)
	{
		for (int i = 0; i < accepted.size; i++)
		{
			object->add_overlap(accepted[i], true);
			if (accepted[i]->kind == k_havok_broadphase_volume_kind)
			{
				accepted[i]->listener->add_overlap(&object->collidable, true);
			}
		}
	}
}

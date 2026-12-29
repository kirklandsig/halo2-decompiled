// @flags /O2 /GL- /GX
// Rechecks the bodies in a query volume, a region that tracks the bodies in it, after a change to the world's
// collision filter. Such a change can affect the volume even when nothing moves.
// The broad phase finds bodies whose bounds overlap the volume. The volume removes rejected
// bodies and asks its listeners whether to admit those that pass the filter.
// Start with physlib_world_refilter_volume_overlaps at the end. Most classes before it are views of the volume,
// the broad phase and the filter with only the parts that it needs.
#include "physlib_shape_owner.h"
#include "physlib_stack_arrays.h"
#include "physlib_growable_array.h"
#include "physlib_volume_notifications.h"

struct s_physlib_overlap_filter_result
{
	bool value;
};

class c_physlib_overlap_collidable;

struct s_physlib_overlap_query_bounds
{
	__m128 minimum;
	__m128 maximum;
};

// A view of a query volume's virtual functions, with the names of PHYSLIB_QUERY_VOLUME_METHODS
// (physlib_virtual_methods.h). No volume in the game does anything in on_overlap_refilter.
// The volume receives the filter results. Its listeners decide whether to admit each new overlap.
class c_physlib_refilter_volume_receiver
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void kind_slot() {}
	virtual void get_bounds(s_physlib_overlap_query_bounds *box) {}
	virtual void add_body(c_physlib_overlap_collidable *other, s_physlib_refilter_flag check_duplicates) {}
	virtual void remove_body(c_physlib_overlap_collidable *other) {}
	virtual void on_overlap_refilter() {}
};

// The broad phase returns a handle embedded in the body's collision record (the collidable).
// The pointer after it is a query volume only when the handle has type k_physlib_broadphase_volume_kind.
struct s_physlib_broadphase_overlap_entry : s_physlib_overlap_pair_endpoint
{
	c_physlib_refilter_volume_receiver *volume;
};

class c_physlib_overlap_collidable : public s_physlib_overlap_body_header, public s_physlib_broadphase_overlap_entry
{
};

// The volume handles overlap events for its own collidable.
class c_physlib_overlap_query_volume : public c_physlib_refilter_volume_receiver
{
public:
	word size_and_flags;
	word reference_count;
	long world;
	c_physlib_overlap_collidable collidable;
};

// A view of the broad phase, the rough search for overlapping boxes. Only query is called here. It appends a pair
// for each box that overlaps the given one, except for grid cell boxes.
class c_physlib_broad_phase_query
{
public:
	virtual void destructor_slot() {}
	virtual void add_box_slot() {}
	virtual void insert_boxes_slot() {}
	virtual void remove_box_slot() {}
	virtual void remove_boxes_slot() {}
	virtual void move_boxes_slot() {}
	virtual void reorder_boxes_slot() {}
	virtual void get_all_bounds_slot() {}
	virtual void get_owner_bounds_slot() {}
	virtual void query(s_physlib_overlap_query_bounds const *box, s_physlib_stack_pair_array *pairs) {}
};

// A view of the collision filter. accept tells whether the filter lets the two bodies collide.
class c_physlib_volume_overlap_filter
{
public:
	virtual s_physlib_overlap_filter_result accept(c_physlib_overlap_collidable const *first,
		c_physlib_overlap_collidable const *second)
	{
		s_physlib_overlap_filter_result result = {false};
		return result;
	}
};

// Holds pointers to bodies that pass or fail the filter. Separate arrays let the volume finish
// all filter tests before it removes or adds any bodies.
// The high bit of the capacity marks storage the array does not own.
// The first append allocates a block with the tag k_physlib_array_block_tag.
struct s_physlib_overlap_candidate_array
{
	PHYSLIB_GROWABLE_ARRAY_MEMBERS(c_physlib_overlap_collidable *)

	s_physlib_overlap_candidate_array() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_overlap_candidate_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(c_physlib_overlap_collidable *),
				k_physlib_array_block_tag);
		}
	}
	void append(c_physlib_overlap_collidable *value)
	{
		if (size == (capacity_and_flags & k_physlib_array_capacity_mask))
		{
			physlib_array_double_capacity(this, sizeof(c_physlib_overlap_collidable *));
		}
		data[size] = value;
		size++;
	}
};

struct s_physlib_volume_filter_owner
{
	char referenced_object_base[8]; // The pair filter follows c_physlib_referenced_object.
	c_physlib_volume_overlap_filter filter;
};

// Reads the broad phase handle stored as an address in a pair.
// The volatile access keeps the handle reads separate to match the original's code.
static inline s_physlib_broadphase_overlap_entry *read_overlap_handle(long const &value)
{
	return *(s_physlib_broadphase_overlap_entry *const volatile *)&value;
}

// Tests other bodies in the volume's bounds against the current collision filter.
// The world asks the volume to remove bodies that fail and add those that pass. If the other body is a volume,
// it receives the same request for this volume. A transform volume ignores bodies without a shape.
// If requested, on_overlap_refilter runs on this volume between removals and additions, even when the query
// finds no pairs.
// Additions check for duplicates because the volume may already contain an accepted body.
// @retail 0x30dce0
void c_physlib_volume_refilter::physlib_world_refilter_volume_overlaps(
	c_physlib_overlap_query_volume *volume, s_physlib_refilter_flag call_on_overlap_refilter)
{
	s_physlib_stack_pair_array pairs(pair_capacity);
	s_physlib_overlap_query_bounds box;
	volume->get_bounds(&box);
	broad_phase->query(&box, &pairs);
	s_physlib_overlap_candidate_array accepted;
	s_physlib_overlap_candidate_array rejected;

	// A bounds query leaves the first handle null. The second identifies the body found,
	// which can be the volume itself. The handle is the collidable's second base,
	// so the downcast steps back over its body header. All filter tests finish before
	// the first removal.
	for (int i = 0; i < pairs.size; i++)
	{
		c_physlib_overlap_collidable *own = &volume->collidable;
		if (read_overlap_handle(pairs.data[i].second) != own)
		{
			if (filter_owner->filter.accept(own,
				static_cast<c_physlib_overlap_collidable *>(read_overlap_handle(pairs.data[i].second))).value)
			{
				accepted.append(static_cast<c_physlib_overlap_collidable *>(read_overlap_handle(pairs.data[i].second)));
			}
			else
			{
				rejected.append(static_cast<c_physlib_overlap_collidable *>(read_overlap_handle(pairs.data[i].second)));
			}
		}
	}

	if (rejected.size != 0)
	{
		for (int i = 0; i < rejected.size; i++)
		{
			volume->remove_body(rejected[i]);
			if (rejected[i]->type == k_physlib_broadphase_volume_kind)
			{
				rejected[i]->volume->remove_body(&volume->collidable);
			}
		}
	}

	if (call_on_overlap_refilter.value)
	{
		volume->on_overlap_refilter();
	}

	if (accepted.size != 0)
	{
		for (int i = 0; i < accepted.size; i++)
		{
			volume->add_body(accepted[i], true);
			if (accepted[i]->type == k_physlib_broadphase_volume_kind)
			{
				accepted[i]->volume->add_body(&volume->collidable, true);
			}
		}
	}
}

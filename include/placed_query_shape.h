// Havok (third-party physics library): a world object that keeps the objects whose bounds overlap its own
// (c_havok_overlap_volume), and the query volumes made from it: a shape placed by a transform and a box. The
// placed shape is built from a description, can fill one and can be set from one.
#ifndef PLACED_QUERY_SHAPE_H
#define PLACED_QUERY_SHAPE_H
#include "contact_volume_slots.h"
#include "havok_world_object.h"
#include "observed_query_volume.h"
#include "havok_world_object_descriptions.h"
#include "havok_stack_arrays.h"

// the smallest and largest corners of a box
struct s_havok_query_volume_bounds
{
	__m128 minimum;
	__m128 maximum;

	// both corners zero, their last lanes very large
	void havok_query_bounds_reset()
	{
		minimum = _mm_setzero_ps();
		maximum = _mm_setzero_ps();
		minimum.m128_f32[3] = 1e30f;
		maximum.m128_f32[3] = 1e30f;
	}
};

// a growable array of pointers, freed when destroyed
struct s_havok_volume_pointer_array
{
	void **data;
	long size;
	long capacity_and_flags;

	s_havok_volume_pointer_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_volume_pointer_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(void *), 0x12);
		}
	}
};

// The broad phase: it finds the objects whose bounds overlap. update_bounds gives an object new bounds and
// lists the pairs that begin and end.
class c_havok_broadphase_overlap_finder
{
public:
	virtual void slot_0() {}
	// adds an object, giving the pairs it begins
	virtual void slot_1(void *handle, s_havok_query_volume_bounds const *bounds, s_havok_stack_pair_array *added) {}
	virtual void slot_2() {}
	// removes an object, giving the pairs it ends
	virtual void slot_3(void *handle, s_havok_stack_pair_array *removed) {}
	virtual void slot_4() {}
	virtual void update_bounds(void **handles, s_havok_query_volume_bounds const *bounds, long count,
		s_havok_stack_pair_array *added, s_havok_stack_pair_array *removed) {}
};

class c_havok_pair_filter_interface
{
public:
	virtual void slot_0() {}
};

// a reference-counted object that is told of the pairs through its second base
class c_havok_referenced_pair_filter : public c_havok_referenced_object, public c_havok_pair_filter_interface
{
};

// what the dispatcher hands the pairs to while it runs
struct s_havok_pair_callback_interface
{
	void const *table;
};

class c_havok_overlap_dispatcher
{
public:
	char unknown0[0x24];
	s_havok_pair_callback_interface *handler;
	char unknown28[0x100 - 0x28];
	// the dispatcher's own handler, put back when a caller is done
	s_havok_pair_callback_interface own_handler;

	void havok_broadphase_dispatch_pair_changes(s_havok_stack_pair_entry const *added, long added_count, s_havok_stack_pair_entry const *removed,
		long removed_count, c_havok_pair_filter_interface *listener);
};

// how far the bounds of a shape are grown
struct s_havok_volume_bounds_tolerance
{
	char unknown0[8];
	float value;
};

class c_havok_overlap_volume;
ELEMENTS_2D91D0(s_havok_volumes, c_havok_overlap_volume *);

// What the volumes reach through their world: the broad phase, the bounds' tolerance, the listener that is
// told of overlaps that begin or end, and the room to reserve for such pairs.
struct s_havok_volume_overlap_world
{
	char unknown0[0xc4];
	c_havok_broadphase_overlap_finder *pair_finder;
	char unknownc8[0xcc - 0xc8];
	s_havok_volume_bounds_tolerance *tolerance;
	c_havok_referenced_pair_filter *pair_listener;
	char unknownd4[0x120 - 0xd4];
	// the volumes in the world (c_contact_query_world::add and remove)
	s_havok_volumes objects;
	char unknown12c[0x130 - 0x12c];
	long next_id;
	char unknown134[0x138 - 0x134];
	c_havok_overlap_dispatcher *dispatcher;
	char unknown13c[0x234 - 0x13c];
	long broadphase_pair_capacity;
	long pair_capacity;
};

// the object's shape and what follows it, at +0xc of the object; the broad phase's handle for the object sits
// 0x10 into it
struct s_havok_volume_shape_header
{
	c_havok_referenced_object *shape;
	long field_4;
	long field_8;
	long field_c;
};

struct s_havok_volume_broadphase_entry
{
	long field_0;
};

struct s_havok_volume_collidable : s_havok_volume_shape_header, s_havok_volume_broadphase_entry
{
};

// puts the object with the smaller key first in each pair, then sorts the pairs
void __cdecl havok_broadphase_prepare_pair_list(s_havok_stack_pair_entry *pairs, long count);

// A world object that keeps the objects whose bounds overlap its own.
class c_havok_overlap_volume : public c_havok_world_object
{
public:
	c_havok_overlap_volume(c_havok_referenced_object *shape, long value)
		: c_havok_world_object(shape, value)
	{
		list.owner = this;
	}

	s_havok_volume_pointer_array overlap_listeners;
	havok_volume_listeners destruction_listeners;

	virtual ~c_havok_overlap_volume();
	virtual void *v3();
	REFERENCED_NEW_2D88A0(0x2c)
#if GAME_BUILD // the world calls a volume through these slots, so the running game needs them
	virtual long kind() = 0;
	virtual void get_bounds(__m128 *out) const = 0;
	virtual void add_body(void *body, bool check) = 0;
	virtual void remove_body(void *body) = 0;
	virtual void slot_9();
	// The world passes a bounds record, which begins with the two corners.
	void get_bounds(s_havok_query_volume_bounds *out) { get_bounds(&out->minimum); }
#endif

	// brings the pairs of overlapping objects up to date with new bounds
	void havok_volume_update_overlaps(s_havok_query_volume_bounds const *bounds);
};

// The shape a placed object holds: slot_5 gives its kind, which the object keeps in shape_kind, and
// get_bounds its bounds under a transform, grown by a tolerance.
class c_havok_query_volume_shape : public c_havok_referenced_object
{
public:
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void *slot_5() { return 0; }
	virtual void get_bounds(s_havok_query_transform const &transform, float tolerance, s_havok_query_volume_bounds *bounds) const {}
};

// A shape placed by a transform, with the bounds it has there.
class c_havok_placed_query_shape : public c_havok_overlap_volume
{
public:
	c_havok_placed_query_shape(s_havok_placed_shape_description const *description);
	virtual ~c_havok_placed_query_shape();
	virtual void *v3();
#if GAME_BUILD
	// The world asks a placed shape through these slots. Only get_bounds is defined for this class; the classes
	// derived from it define the others.
	virtual void get_bounds(__m128 *out) const;
	virtual void cast_bodies(__m128 const *start, s_havok_volume_cast_request const *cast, void *collector, void *start_collector) = 0;
	virtual void query_second(long collector) = 0;
	virtual void query_first(long collector) = 0;
	virtual void set_shape(c_havok_query_volume_shape *shape) = 0;
#endif

	void *shape_kind;
	s_havok_query_volume_bounds bounds;
	s_havok_query_transform transform;

	// fills the description from the object
	void havok_query_shape_get_description(s_havok_placed_shape_description *description) const;
	void havok_query_shape_get_bounds(s_havok_query_volume_bounds *bounds_out) const;
	// sets the object from the description
	void havok_query_shape_apply_description(s_havok_placed_shape_description const *description);
	// gives the object another shape, its bounds brought up to date
	void havok_placed_shape_replace(c_havok_query_volume_shape *shape);
};

typedef char assert_placed_word_array[offsetof(c_havok_placed_query_shape, overlap_listeners) == 0x3c ? 1 : -1];
typedef char assert_placed_listeners[offsetof(c_havok_placed_query_shape, destruction_listeners) == 0x48 ? 1 : -1];
typedef char assert_placed_base_size[sizeof(c_havok_placed_query_shape) == 0xc0 ? 1 : -1];

// a description with bounds, whose corners are zero when built
struct c_contact_query_bounds_info : s_havok_query_volume_description
{
	c_contact_query_bounds_info();

	s_havok_query_volume_bounds bounds;
};

// a description with a transform
struct c_contact_query_transform_info : s_havok_placed_shape_description
{
	c_contact_query_transform_info();
};

// A placed shape that also keeps the bodies found in it, in an array that is empty when built.
class c_contact_query_transform_volume : public c_havok_placed_query_shape
{
public:
	c_contact_query_transform_volume(c_contact_query_transform_info const *info);
	// defined in havok_transform_volume_destruction.cpp
	virtual ~c_contact_query_transform_volume();
	CONTACT_VOLUME_SLOTS

	REFERENCED_NEW_WITH_RELEASE(0x2c, s_havok_volume_allocation_header, havok_query_volume_free_block)

	s_havok_volume_pointer_array bodies;
};

typedef char assert_transform_volume_size[(sizeof(c_contact_query_transform_volume) == 0xd0) ? 1 : -1];
typedef char assert_transform_volume_bodies[(offsetof(c_contact_query_transform_volume, bodies) == 0xc0) ? 1 : -1];

// A volume that is only a box: its bounds are set from a description
// (havok_bounds_volume_apply_description) or directly (havok_bounds_volume_set_corners).
class c_havok_box_query_volume : public c_havok_overlap_volume
{
public:
	void *field_54;
	s_havok_query_volume_bounds bounds;
};

#endif

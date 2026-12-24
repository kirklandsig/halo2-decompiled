// Havok uses boxes and shapes placed by a transform to query the world. The common base
// c_havok_overlap_volume reports changes in which objects overlap the volume's bounds.
// A placed shape can read and write its placement and properties through a description.
#ifndef PLACED_QUERY_SHAPE_H
#define PLACED_QUERY_SHAPE_H
#include "contact_volume_slots.h"
#include "havok_world_object.h"
#include "observed_query_volume.h"
#include "havok_world_object_descriptions.h"
#include "havok_stack_arrays.h"

struct s_havok_query_volume_bounds
{
	__m128 minimum;
	__m128 maximum;

	// Both corners start at the origin with 1e30 in the fourth lane.
	void havok_query_bounds_reset()
	{
		minimum = _mm_setzero_ps();
		maximum = _mm_setzero_ps();
		minimum.m128_f32[3] = 1e30f;
		maximum.m128_f32[3] = 1e30f;
	}
};

// The array frees its storage on destruction only if the high bit of capacity_and_flags is clear.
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

// The broad phase finds objects whose bounds overlap. When bounds change, update_bounds reports
// which pairs start or stop overlapping.
class c_havok_broadphase_overlap_finder
{
public:
	virtual void slot_0() {}
	// Adding an object reports its new overlaps.
	virtual void slot_1(void *handle, s_havok_query_volume_bounds const *bounds, s_havok_stack_pair_array *added) {}
	virtual void slot_2() {}
	// Removing an object reports the overlaps that end.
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

// The dispatcher receives a pointer to the second base of this reference-counted listener.
class c_havok_referenced_pair_filter : public c_havok_referenced_object, public c_havok_pair_filter_interface
{
};

// The dispatcher forwards pairs to the current callback.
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
	// Callers restore this handler after using a temporary one.
	s_havok_pair_callback_interface own_handler;

	void havok_broadphase_dispatch_pair_changes(s_havok_stack_pair_entry const *added, long added_count, s_havok_stack_pair_entry const *removed,
		long removed_count, c_havok_pair_filter_interface *listener);
};

// The world expands shape bounds by this tolerance.
struct s_havok_volume_bounds_tolerance
{
	char unknown0[8];
	float value;
};

class c_havok_overlap_volume;
ELEMENTS_2D91D0(s_havok_volumes, c_havok_overlap_volume *);

// The world supplies the broad phase, the bounds tolerance and the listener for changes in overlap.
// The two capacities size the temporary lists of pairs.
struct s_havok_volume_overlap_world
{
	char unknown0[0xc4];
	c_havok_broadphase_overlap_finder *pair_finder;
	char unknownc8[0xcc - 0xc8];
	s_havok_volume_bounds_tolerance *tolerance;
	c_havok_referenced_pair_filter *pair_listener;
	char unknownd4[0x120 - 0xd4];
	// c_contact_query_world::add and remove maintain this list of volumes.
	s_havok_volumes objects;
	char unknown12c[0x130 - 0x12c];
	long next_id;
	char unknown134[0x138 - 0x134];
	c_havok_overlap_dispatcher *dispatcher;
	char unknown13c[0x234 - 0x13c];
	long broadphase_pair_capacity;
	long pair_capacity;
};

// The shape header starts at offset 0xc in the world object. The broad phase uses the entry
// immediately after this 0x10-byte header as its handle.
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

// The smaller key comes first in each pair before the pairs are sorted.
void __cdecl havok_broadphase_prepare_pair_list(s_havok_stack_pair_entry *pairs, long count);

// The base volume stores listeners for overlaps and destruction.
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
#if GAME_BUILD // The PC game needs these slots for calls from the world.
	virtual long kind() = 0;
	virtual void get_bounds(__m128 *out) const = 0;
	virtual void add_body(void *body, bool check) = 0;
	virtual void remove_body(void *body) = 0;
	virtual void slot_9();
	// The world passes a bounds record, which begins with the two corners.
	void get_bounds(s_havok_query_volume_bounds *out) { get_bounds(&out->minimum); }
#endif

	// Only volumes in a world report changes in overlap.
	void havok_volume_update_overlaps(s_havok_query_volume_bounds const *bounds);
};

// The placed volume stores the result of slot_5 in shape_kind. The shape computes its bounds
// under the supplied transform and expands them by the tolerance.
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

// The placed volume computes bounds from its shape, transform and the world's tolerance.
class c_havok_placed_query_shape : public c_havok_overlap_volume
{
public:
	c_havok_placed_query_shape(s_havok_placed_shape_description const *description);
	virtual ~c_havok_placed_query_shape();
	virtual void *v3();
#if GAME_BUILD
	// The PC game calls these methods through the placed shape. Derived classes supply all but get_bounds.
	virtual void get_bounds(__m128 *out) const;
	virtual void cast_bodies(__m128 const *start, s_havok_volume_cast_request const *cast, void *collector, void *start_collector) = 0;
	virtual void query_second(long collector) = 0;
	virtual void query_first(long collector) = 0;
	virtual void set_shape(c_havok_query_volume_shape *shape) = 0;
#endif

	void *shape_kind;
	s_havok_query_volume_bounds bounds;
	s_havok_query_transform transform;

	// The caller supplies an empty property list because the object appends its properties.
	void havok_query_shape_get_description(s_havok_placed_shape_description *description) const;
	void havok_query_shape_get_bounds(s_havok_query_volume_bounds *bounds_out) const;
	// Transform changes within 0.0001 leave the current pose intact.
	void havok_query_shape_apply_description(s_havok_placed_shape_description const *description);
	// Replacing a shape updates overlaps only if the volume belongs to a world.
	void havok_placed_shape_replace(c_havok_query_volume_shape *shape);
};

typedef char assert_placed_word_array[offsetof(c_havok_placed_query_shape, overlap_listeners) == 0x3c ? 1 : -1];
typedef char assert_placed_listeners[offsetof(c_havok_placed_query_shape, destruction_listeners) == 0x48 ? 1 : -1];
typedef char assert_placed_base_size[sizeof(c_havok_placed_query_shape) == 0xc0 ? 1 : -1];

// Both corners start at the origin.
struct c_contact_query_bounds_info : s_havok_query_volume_description
{
	c_contact_query_bounds_info();

	s_havok_query_volume_bounds bounds;
};

struct c_contact_query_transform_info : s_havok_placed_shape_description
{
	c_contact_query_transform_info();
};

// A placed shape that also keeps the bodies found in it, in an array that is empty when built.
class c_contact_query_transform_volume : public c_havok_placed_query_shape
{
public:
	c_contact_query_transform_volume(c_contact_query_transform_info const *info);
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

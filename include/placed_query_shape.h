/* Box and shape queries in the physics world. Moving a volume changes which bodies overlap
   its bounds. A placed shape can also test those bodies for contacts along a path. */

#ifndef PLACED_QUERY_SHAPE_H
#define PLACED_QUERY_SHAPE_H

#include "contact_volume_slots.h"
#include "havok_world_object.h"
#include "observed_query_volume.h"
#include "havok_bounds_description.h"
#include "havok_stack_arrays.h"
#include "layout_checks.h"

#define k_volume_array_external_storage_flag 0x80000000

enum
{
	k_volume_array_capacity_mask = 0x7fffffff,
	k_volume_array_allocation_tag = 0x12
};

/* A volume keeps listeners or overlapping bodies here. The high capacity bit marks borrowed storage. */
struct s_havok_volume_pointer_array
{
	void **data;
	long size;
	long capacity_and_flags;

	s_havok_volume_pointer_array() : data(0), size(0), capacity_and_flags(k_volume_array_external_storage_flag) {}
	~s_havok_volume_pointer_array()
	{
		if ((capacity_and_flags & k_volume_array_external_storage_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_volume_array_capacity_mask) * sizeof(void *),
				k_volume_array_allocation_tag);
		}
	}
};

/* The broad phase finds objects whose bounds overlap. When bounds change, update_bounds reports
   which pairs start or stop overlapping. */
class c_havok_broadphase_overlap_finder
{
public:
	virtual void slot_0() {}
	/* Adding an object reports its new overlaps. */
	virtual void slot_1(void *handle, s_havok_query_volume_bounds const *bounds, s_havok_stack_pair_array *added) {}
	virtual void slot_2() {}
	/* Removing an object reports the overlaps that end. */
	virtual void slot_3(void *handle, s_havok_stack_pair_array *removed) {}
	virtual void slot_4() {}
	virtual void update_bounds(void **handles, s_havok_query_volume_bounds const *bounds, long count,
		s_havok_stack_pair_array *added, s_havok_stack_pair_array *removed) {}
};

/* The dispatcher calls the filter through this base. The full accept signature is in havok_broadphase_pairs.h. */
class c_havok_pair_filter_interface
{
public:
	virtual void slot_0() {}
};

/* The dispatcher receives a pointer to the second base of this reference-counted listener. */
class c_havok_referenced_pair_filter : public c_havok_referenced_object, public c_havok_pair_filter_interface
{
};

/* The dispatcher forwards pairs to the current callback. */
struct s_havok_pair_callback_interface
{
	void const *table;
};

/* The world's pair listener table. Entity insertion may temporarily replace one listener
   to collect pairs for a fixed body. */
class c_havok_overlap_dispatcher
{
public:
	char preceding_slots[0x24];
	s_havok_pair_callback_interface *handler;
	char following_slots[0x100 - 0x28];
	/* Callers restore this handler after using a temporary one. */
	s_havok_pair_callback_interface own_handler;

	/* When both lists have entries, prepare each with havok_broadphase_prepare_pair_list
	   so matching additions and removals cancel. Only additions go through the filter. */
	void havok_broadphase_dispatch_pair_changes(
		s_havok_stack_pair_entry const *added, long added_count,
		s_havok_stack_pair_entry const *removed, long removed_count,
		c_havok_pair_filter_interface *pair_filter);
};

CHECK_OFFSET(c_havok_overlap_dispatcher, handler, 0x24);
CHECK_OFFSET(c_havok_overlap_dispatcher, own_handler, 0x100);

/* The world expands shape bounds by this tolerance. */
struct s_havok_volume_bounds_tolerance
{
	void *dispatcher;
	void *filter;
	float value;
};

class c_havok_overlap_volume;
HAVOK_GROWABLE_ARRAY(s_havok_volumes, c_havok_overlap_volume *);

/* The world supplies the broad phase, the bounds tolerance and the filter for new pairs.
   The two capacities size the temporary lists of pairs. */
struct s_havok_volume_overlap_world
{
	char unknown0[0xc4];
	c_havok_broadphase_overlap_finder *pair_finder;
	void *collision_dispatcher;
	s_havok_volume_bounds_tolerance *tolerance;
	c_havok_referenced_pair_filter *pair_filter;
	char unknownd4[0x120 - 0xd4];
	/* c_contact_query_world::add and remove maintain this list of volumes. */
	s_havok_volumes objects;
	char step_flags[4];
	long next_id;
	long next_fixed_id;
	c_havok_overlap_dispatcher *dispatcher;
	char unknown13c[0x234 - 0x13c];
	long broadphase_pair_capacity; /* Pairs on insertion and removal. */
	long pair_capacity; /* Pairs added or removed when the bounds change. */
};

CHECK_OFFSET(s_havok_volume_overlap_world, collision_dispatcher, 0xc8);
CHECK_OFFSET(s_havok_volume_overlap_world, pair_filter, 0xd0);
CHECK_OFFSET(s_havok_volume_overlap_world, step_flags, 0x12c);
CHECK_OFFSET(s_havok_volume_overlap_world, next_fixed_id, 0x134);
CHECK_OFFSET(s_havok_volume_overlap_world, broadphase_pair_capacity, 0x234);

/* The shape header starts at offset 0xc in the world object. The broad phase uses the entry
   immediately after this 0x10-byte header as its handle. */
struct s_havok_volume_shape_header
{
	c_havok_referenced_object *shape;
	long key; /* NONE for a standalone shape. */
	long placement; /* Address of the bounds followed by the transform for a placed shape. */
	long parent;
};

/* The handle starts with the index of the box in the broad phase. */
struct s_havok_volume_broadphase_entry
{
	long box_index;
};

/* Converting this view to its second base gives the broad phase the handle after the shape header. */
struct s_havok_volume_collidable : s_havok_volume_shape_header, s_havok_volume_broadphase_entry
{
};

/* This world object view uses pointers for the overlap listeners that
   c_havok_observed_query_volume stores as words. Both share the destruction listener array. */
class c_havok_overlap_volume : public c_havok_world_object
{
public:
	c_havok_overlap_volume(c_havok_referenced_object *shape, long broadphase_type)
		: c_havok_world_object(shape, broadphase_type)
	{
		list.owner = this;
	}

	s_havok_volume_pointer_array overlap_listeners;
	havok_volume_listeners destruction_listeners;

	virtual ~c_havok_overlap_volume();
	virtual void *get_type_descriptor();
	HAVOK_REFERENCED_NEW(k_havok_volume_allocation_tag)
#if GAME_BUILD
	/* The PC game needs these slots for calls from the world. */
	/* Zero selects a box and one selects a placed shape. */
	virtual long kind() = 0;
	virtual void get_bounds(__m128 *out) const = 0;
	/* Listeners can reject an entering body. With duplicate checking on, they still hear
	   about a duplicate but the volume skips insertion. Placed shapes ignore bodies without
	   a shape on both entry and removal. */
	virtual void add_body(void *item, bool check_duplicates) = 0;
	/* Notifies listeners even for an absent body. A box removes the first match and a placed
	   shape removes the last. The last entry fills the gap. */
	virtual void remove_body(void *entry) = 0;
	virtual void slot_9();
	/* The world passes a bounds record, which begins with the two corners. */
	void get_bounds(s_havok_query_volume_bounds *out) { get_bounds(&out->minimum); }
#endif

	/* Reports changed overlaps and closes gaps in the listener list. Does nothing outside a world. */
	void havok_volume_update_overlaps(s_havok_query_volume_bounds const *bounds);
};

/* The placed volume stores the result of slot_5 in shape_kind. The shape computes its bounds
   under the supplied transform and expands them by the tolerance. */
class c_havok_query_volume_shape : public c_havok_referenced_object
{
public:
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void *slot_5() { return 0; }
	virtual void get_bounds(
		s_havok_query_transform const &transform, float tolerance, s_havok_query_volume_bounds *bounds) const {}
};

struct hkTransform;

/* The placed volume computes bounds from its shape, transform and the world's tolerance.
   havok_transform_query_volume.h uses the listener base for body list maintenance. */
class c_havok_placed_query_shape : public c_havok_overlap_volume
{
public:
	c_havok_placed_query_shape(s_havok_placed_shape_description const *description);
	virtual ~c_havok_placed_query_shape();
	virtual void *get_type_descriptor();
#if GAME_BUILD
	/* The PC game calls these methods through the placed shape. Derived classes supply all but get_bounds. */
	virtual void get_bounds(__m128 *out) const;
	/* Places the volume at start and updates its overlaps for the whole path to cast->end
	   in world space. The volume stays at start. The optional start collector gets initial contacts. */
	virtual void cast_bodies(
		__m128 const *start, s_havok_volume_cast_request const *cast,
		void *collector, void *start_collector) = 0;
	/* Both queries test overlapping bodies in reverse order and report to the supplied collector. */
	virtual void query_closest_points(long collector) = 0;
	virtual void query_penetrations(long collector) = 0;
	virtual void set_shape(c_havok_query_volume_shape *shape) = 0;
#endif

	void *shape_kind; /* Integer shape kind used as a row index in the world's query tables. */
	s_havok_query_volume_bounds bounds; /* Start of body.placement. Queries compute fresh bounds separately. */
	s_havok_query_transform transform;

	void query_shape_set_transform(hkTransform const &transform);

	/* The caller supplies an empty property list because the object appends its properties. */
	void havok_query_shape_get_description(s_havok_placed_shape_description *description) const;

	/* Computes both corners using the current transform and the owning world's tolerance. */
	void havok_query_shape_get_bounds(s_havok_query_volume_bounds *bounds_out) const;

	/* Replaces the filter and properties, keeping the current shape. Updates the pose only
	   if an x, y or z component of a rotation column or the translation differs by more than
	   0.0001. That update requires a world to recompute bounds and report overlaps. */
	void havok_query_shape_apply_description(s_havok_placed_shape_description const *description);

	/* Retains the new shape before releasing the old one. Only a volume in a world updates overlaps. */
	void havok_placed_shape_replace(c_havok_query_volume_shape *shape);
};

CHECK_OFFSET(c_havok_placed_query_shape, overlap_listeners, 0x3c);
CHECK_OFFSET(c_havok_placed_query_shape, destruction_listeners, 0x48);
CHECK_OFFSET(c_havok_placed_query_shape, shape_kind, 0x54);
CHECK_OFFSET(c_havok_placed_query_shape, bounds, 0x60);
CHECK_OFFSET(c_havok_placed_query_shape, transform, 0x80);
CHECK_SIZE(c_havok_placed_query_shape, 0xc0);

/* The game views these descriptions with its own vector and transform types in
   havok_component_query_volumes.h. Both use the same world object settings. */

/* The description starts with the identity transform. havok_component_query_volumes.h
   exposes the same settings with the game's hkTransform and property array. */
struct c_contact_query_transform_info : s_havok_placed_shape_description
{
	c_contact_query_transform_info();
};

/* Construction starts with an empty array of body pointers. The destructor in the
   havok_transform_query_volume.h view frees it as words before notifying listeners. */
class c_contact_query_transform_volume : public c_havok_placed_query_shape
{
public:
	c_contact_query_transform_volume(c_contact_query_transform_info const *info);
	virtual ~c_contact_query_transform_volume();
	CONTACT_VOLUME_SLOTS

	REFERENCED_NEW_WITH_RELEASE(k_havok_volume_allocation_tag,
		s_havok_volume_allocation_header, havok_query_volume_free_block)

	s_havok_volume_pointer_array bodies;
};

CHECK_SIZE(c_contact_query_transform_volume, 0xd0);
CHECK_OFFSET(c_contact_query_transform_volume, bodies, 0xc0);

/* A box query gets its bounds from a description or directly from a pair of corners. */
class c_havok_box_query_volume : public c_havok_overlap_volume
{
public:
	void *field_54;
	s_havok_query_volume_bounds bounds;
};

/* Puts the smaller key first in each pair and sorts the pairs by first key, then second key. */
void __cdecl havok_broadphase_prepare_pair_list(s_havok_stack_pair_entry *pairs, long count);

#endif

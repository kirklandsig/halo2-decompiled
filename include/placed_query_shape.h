/* Box and shape queries track bodies that overlap a volume in the physics world.
   Start at c_havok_overlap_volume for the shared listeners and overlap updates.
   c_havok_box_query_volume uses two corners. c_havok_placed_query_shape uses a shape
   and a transform. Its derived class c_contact_query_transform_volume keeps the bodies
   that the shape can test for contacts along a path. havok_broadphase_prepare_pair_list
   sorts the overlap pairs. */

#ifndef PLACED_QUERY_SHAPE_H
#define PLACED_QUERY_SHAPE_H

#include "contact_volume_slots.h"
#include "havok_world_object.h"
#include "observed_query_volume.h"
#include "havok_bounds_description.h"
#include "havok_stack_arrays.h"
#include "layout_checks.h"
#include "havok_overlap_dispatcher.h"
#include "physics_allocator.h"

/* A volume keeps listeners or overlapping bodies here. The high capacity bit marks borrowed storage. */
struct s_havok_volume_pointer_array
{
	void **data;
	long size;
	long capacity_and_flags;

	s_havok_volume_pointer_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_volume_pointer_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(void *),
				k_havok_array_block_tag);
		}
	}
};

/* The broad phase finds objects whose bounds overlap. When bounds change, update_bounds reports
   which pairs start or stop overlapping. This view of c_havok_axis_sweep has the first functions of its table.
   Those called _slot only keep the others in their places. */
class c_havok_broadphase_overlap_finder
{
public:
	virtual void destructor_slot() {}
	/* Adding an object reports its new overlaps. */
	virtual void havok_sweep_add_box(void *handle, s_havok_query_volume_bounds const *bounds, s_havok_stack_pair_array *added) {}
	virtual void insert_boxes_slot() {}
	/* Removing an object reports the overlaps that end. */
	virtual void havok_sweep_remove_box(void *handle, s_havok_stack_pair_array *removed) {}
	virtual void remove_boxes_slot() {}
	virtual void update_bounds(void **handles, s_havok_query_volume_bounds const *bounds, long count,
		s_havok_stack_pair_array *added, s_havok_stack_pair_array *removed) {}
};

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
	/* Returns the volume kind, zero for a box and one for a placed shape. */
	virtual long kind() = 0;
	virtual void get_bounds(__m128 *out) const = 0;
	/* Adds an entering body to the overlap list if the listeners accept it.
	   With duplicate checking on, listeners still hear about a duplicate but the volume
	   skips insertion. Placed shapes ignore bodies without a shape on both entry and removal. */
	virtual void add_body(void *item, bool check_duplicates) = 0;
	/* Notifies listeners even for an absent body. A box removes the first match and a placed
	   shape removes the last. The last entry fills the gap. */
	virtual void remove_body(void *entry) = 0;
	virtual void empty_overlap_callback();
	/* Writes the minimum and maximum corners, in that order, into the bounds record
	   that the world supplies. */
	void get_bounds(s_havok_query_volume_bounds *out) { get_bounds(&out->minimum); }
#endif

	/* Reports changed overlaps and closes gaps in the listener list. Does nothing outside a world. */
	void havok_volume_update_overlaps(s_havok_query_volume_bounds const *bounds);
};

/* The collision shape that a placed volume tests with. shape_kind returns an e_havok_shape_type, which the
   volume keeps in its own shape_kind. That is not the volume's kind(), which tells a box from a placed shape.
   get_bounds computes the bounds under the supplied transform and expands them by the tolerance. */
class c_havok_query_volume_shape : public c_havok_referenced_object
{
public:
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void *shape_kind() { return 0; }
	virtual void get_bounds(
		s_havok_query_transform const &transform, float tolerance, s_havok_query_volume_bounds *bounds) const {}
};

struct hkTransform;

/* The placed volume computes bounds from its shape, transform and the world's tolerance.
   havok_transform_query_volume.h has a view with the listeners as its base. */
class c_havok_placed_query_shape : public c_havok_overlap_volume
{
public:
	c_havok_placed_query_shape(s_havok_placed_shape_description const *description);
	virtual ~c_havok_placed_query_shape();
	virtual void *get_type_descriptor();
#if GAME_BUILD
	/* Computes the shape's bounds at its current transform using the world's tolerance.
	   The volume must belong to a world. The PC game calls these methods through the
	   placed shape. Derived classes supply all but get_bounds. */
	virtual void get_bounds(__m128 *out) const;
	/* Tests the shape along the path from start to cast->end in world space and sends hits
	   to the collector. The volume must belong to a world. It stays at start with its overlaps
	   updated for the whole path. The optional start collector gets initial contacts. */
	virtual void cast_bodies(
		__m128 const *start, s_havok_volume_cast_request const *cast,
		void *collector, void *start_collector) = 0;
	/* Finds the closest points between the shape and each overlapping body.
	   query_penetrations reports the pairs that penetrate each other. Both queries require
	   a world and visit the overlap list in reverse order. They send results to the collector. */
	virtual void query_closest_points(long collector) = 0;
	virtual void query_penetrations(long collector) = 0;
	virtual void set_shape(c_havok_query_volume_shape *shape) = 0;
#endif

	void *shape_kind; /* Integer shape kind used as a row index in the world's query tables. */
	s_havok_query_volume_bounds bounds; /* Start of body.placement. Queries compute fresh bounds separately. */
	s_havok_query_transform transform;

	/* Moves the volume to the given place and updates its bounds and overlaps in the broad phase.
	   The volume must belong to a world. */
	void query_shape_set_transform(hkTransform const &transform);

	/* Copies the shape, broad phase type, collision filter, properties and transform into the description.
	   The caller supplies an empty property list because the object appends its properties. */
	void havok_query_shape_get_description(s_havok_placed_shape_description *description) const;

	/* Computes both corners using the current transform and the owning world's tolerance.
	   The volume must belong to a world. */
	void havok_query_shape_get_bounds(s_havok_query_volume_bounds *bounds_out) const;

	/* Applies a description's filter, properties and transform, keeping the current shape. Updates the pose only
	   if an x, y or z component of a rotation column or the translation differs by more than
	   0.0001. That update requires a world to recompute bounds and report overlaps. */
	void havok_query_shape_apply_description(s_havok_placed_shape_description const *description);

	/* Gives the volume another collision shape. Retains the new shape before releasing the old one.
	   Only a volume in a world updates overlaps. */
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
		s_havok_block_header, havok_query_volume_free_block)

	s_havok_volume_pointer_array bodies;
};

CHECK_SIZE(c_contact_query_transform_volume, 0xd0);
CHECK_OFFSET(c_contact_query_transform_volume, bodies, 0xc0);

/* A box query gets its bounds from a description or directly from a pair of corners. */
class c_havok_box_query_volume : public c_havok_overlap_volume
{
public:
	byte bounds_padding[0x60 - 0x54]; /* Unused space before the 16-byte aligned corners. */
	s_havok_query_volume_bounds bounds;
};

CHECK_OFFSET(c_havok_box_query_volume, bounds, 0x60);

/* Puts the smaller key first in each pair and sorts the pairs by first key, then second key. */
void __cdecl havok_broadphase_prepare_pair_list(s_havok_overlap_pair *pairs, long count);

#endif

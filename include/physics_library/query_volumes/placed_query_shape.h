/* Query volumes: boxes and placed shapes in the physics world that track the bodies overlapping them.
   Start at c_physlib_overlap_volume for the shared listeners and overlap updates.
   c_physlib_box_query_volume uses two corners. c_physlib_placed_query_volume uses a shape
   and a transform. Its derived class c_contact_query_transform_volume keeps the bodies
   that the shape can test for contacts along a path. physlib_broadphase_prepare_pair_list
   sorts the overlap pairs. */

#ifndef PLACED_QUERY_SHAPE_H
#define PLACED_QUERY_SHAPE_H

#include "contact_volume_slots.h"
#include "physlib_world_object.h"
#include "observed_query_volume.h"
#include "physlib_bounds_description.h"
#include "physlib_stack_arrays.h"
#include "layout_checks.h"
#include "physlib_overlap_dispatcher.h"
#include "physics_allocator.h"
#include "physlib_virtual_methods.h"

/* A growable array of pointers, in which a volume keeps its listeners or the bodies that overlap it. The high bit
   of capacity_and_flags marks borrowed storage. */
struct s_physlib_volume_pointer_array
{
	void **data;
	long size;
	long capacity_and_flags;

	s_physlib_volume_pointer_array() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_volume_pointer_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(void *),
				k_physlib_array_block_tag);
		}
	}
};

/* The broad phase finds objects whose bounds overlap. When bounds change, update_bounds reports
   which pairs start or stop overlapping. This view of c_physlib_axis_sweep has the first functions of its table.
   Those called _slot only keep the others in their places. */
class c_physlib_broadphase_overlap_finder
{
public:
	virtual void destructor_slot() {}
	/* Adding an object reports its new overlaps. */
	virtual void physlib_sweep_add_box(void *handle, s_physlib_query_volume_bounds const *bounds, s_physlib_stack_pair_array *added) {}
	virtual void insert_boxes_slot() {}
	/* Removing an object reports the overlaps that end. */
	virtual void physlib_sweep_remove_box(void *handle, s_physlib_stack_pair_array *removed) {}
	virtual void remove_boxes_slot() {}
	virtual void update_bounds(void **handles, s_physlib_query_volume_bounds const *bounds, long count,
		s_physlib_stack_pair_array *added, s_physlib_stack_pair_array *removed) {}
};

/* The settings of the world that hold the tolerance by which it expands the bounds of shapes. */
struct s_physlib_volume_bounds_tolerance
{
	void *dispatcher;
	void *filter;
	float value;
};

class c_physlib_overlap_volume;
PHYSLIB_GROWABLE_ARRAY(s_physlib_volumes, c_physlib_overlap_volume *);

/* The physics world as query volumes see it. It supplies the broad phase, the bounds tolerance and the filter for
   new pairs, and it lists its volumes. The two capacities size the temporary lists of pairs. */
struct s_physlib_volume_overlap_world
{
	char unknown0[0xc4];
	c_physlib_broadphase_overlap_finder *pair_finder;
	void *collision_dispatcher;
	s_physlib_volume_bounds_tolerance *tolerance;
	c_physlib_referenced_pair_filter *collision_filter;
	char unknownd4[0x120 - 0xd4];
	s_physlib_volumes volumes; /* The world's query volumes. c_contact_query_world::add and remove maintain the list. */
	char step_flags[4];
	long next_id;
	long next_fixed_id;
	c_physlib_overlap_dispatcher *dispatcher;
	char unknown13c[0x234 - 0x13c];
	long broadphase_pair_capacity; /* Pairs on insertion and removal. */
	long pair_capacity; /* Pairs added or removed when the bounds change. */
};

CHECK_OFFSET(s_physlib_volume_overlap_world, collision_dispatcher, 0xc8);
CHECK_OFFSET(s_physlib_volume_overlap_world, collision_filter, 0xd0);
CHECK_OFFSET(s_physlib_volume_overlap_world, step_flags, 0x12c);
CHECK_OFFSET(s_physlib_volume_overlap_world, next_fixed_id, 0x134);
CHECK_OFFSET(s_physlib_volume_overlap_world, broadphase_pair_capacity, 0x234);

/* The collision shape of a volume and where it lies. This header starts at offset 0xc in the world object. The broad
   phase uses the entry immediately after its 0x10 bytes as its handle. */
struct s_physlib_volume_shape_header
{
	c_physlib_referenced_object *shape;
	long key; /* NONE for a standalone shape. */
	long placement; /* Address of the bounds followed by the transform for a placed shape. */
	long parent;
};

/* The handle by which the broad phase knows a volume. It starts with the index of the volume's box. */
struct s_physlib_volume_broadphase_entry
{
	long box_index;
};

/* Converting this view to its second base gives the broad phase the handle after the shape header. */
struct s_physlib_volume_collidable : s_physlib_volume_shape_header, s_physlib_volume_broadphase_entry
{
};

/* The base of box volumes and placed volumes. Overlap listeners can reject a body that enters and hear when one
   leaves. Destruction listeners hear when the volume goes away.
   This world object view uses pointers for the overlap listeners that
   c_physlib_observed_query_volume stores as words. Both share the destruction listener array. */
class c_physlib_overlap_volume : public c_physlib_world_object
{
public:
	c_physlib_overlap_volume(c_physlib_referenced_object *shape, long broadphase_type)
		: c_physlib_world_object(shape, broadphase_type)
	{
		list.owner = this;
	}

	s_physlib_volume_pointer_array overlap_listeners;
	physlib_volume_listeners destruction_listeners;

	virtual ~c_physlib_overlap_volume();
	virtual void *get_type_descriptor();
	PHYSLIB_REFERENCED_NEW(k_physlib_volume_allocation_tag)
	PHYSLIB_OVERLAP_VOLUME_METHODS

	/* Reports changed overlaps and closes gaps in the listener list. Does nothing outside a world. */
	void physlib_volume_update_overlaps(s_physlib_query_volume_bounds const *bounds);
};

/* The collision shape that a placed volume tests with. shape_kind returns an e_physlib_shape_type, which the
   volume keeps in its own shape_kind. That is not the volume's kind(), which tells a box from a placed shape.
   get_bounds computes the bounds under the supplied transform and expands them by the tolerance. */
class c_physlib_query_volume_shape : public c_physlib_referenced_object
{
public:
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void *shape_kind() { return 0; }
	virtual void get_bounds(
		s_physlib_query_transform const &transform, float tolerance, s_physlib_query_volume_bounds *bounds) const {}
};

struct s_physlib_pose;

/* A volume that holds a collision shape and the transform that places it.
   It computes bounds from its shape, transform and the world's tolerance.
   physlib_transform_query_volume.h has a view with the listeners as its base. */
class c_physlib_placed_query_volume : public c_physlib_overlap_volume
{
public:
	/* Starts with the shape, filter and transform of the description, outside any world. */
	c_physlib_placed_query_volume(s_physlib_placed_shape_description const *description);
	virtual ~c_physlib_placed_query_volume();
	virtual void *get_type_descriptor();
	PHYSLIB_PLACED_SHAPE_METHODS

	void *shape_kind; /* An e_physlib_shape_type held as a pointer, the row in the world's query tables. */
	s_physlib_query_volume_bounds bounds; /* body.placement points here. Queries compute fresh bounds separately. */
	s_physlib_query_transform transform;

	/* Moves the volume to the given place and updates its bounds and overlaps in the broad phase.
	   The volume must belong to a world. */
	void query_shape_set_transform(s_physlib_pose const &transform);

	/* Copies the shape, broad phase type, collision filter, properties and transform into the description.
	   The caller supplies an empty property list because the object appends its properties. */
	void physlib_query_shape_get_description(s_physlib_placed_shape_description *description) const;

	/* Computes both corners using the current transform and the owning world's tolerance.
	   The volume must belong to a world. */
	void physlib_query_shape_get_bounds(s_physlib_query_volume_bounds *bounds_out) const;

	/* Applies a description's filter, properties and transform, keeping the current shape. Updates the pose only
	   if an x, y or z component of a rotation column or the translation differs by more than
	   0.0001. That update requires a world to recompute bounds and report overlaps. */
	void physlib_query_shape_apply_description(s_physlib_placed_shape_description const *description);

	/* Gives the volume another collision shape. Retains the new shape before releasing the old one.
	   Only a volume in a world updates overlaps. */
	void physlib_placed_shape_replace(c_physlib_query_volume_shape *shape);
};

CHECK_OFFSET(c_physlib_placed_query_volume, overlap_listeners, 0x3c);
CHECK_OFFSET(c_physlib_placed_query_volume, destruction_listeners, 0x48);
CHECK_OFFSET(c_physlib_placed_query_volume, shape_kind, 0x54);
CHECK_OFFSET(c_physlib_placed_query_volume, bounds, 0x60);
CHECK_OFFSET(c_physlib_placed_query_volume, transform, 0x80);
CHECK_SIZE(c_physlib_placed_query_volume, 0xc0);

/* The settings to build a c_contact_query_transform_volume from. The description starts with the
   identity transform. physlib_component_query_volumes.h exposes the same settings with the game's
   s_physlib_pose and property array. */
struct c_contact_query_transform_info : s_physlib_placed_shape_description
{
	c_contact_query_transform_info();
};

/* A placed volume that also lists the bodies overlapping it. Casts and pair queries test its shape against them.
   Construction starts with an empty array of body pointers. The destructor in the
   physlib_transform_query_volume.h view frees it as words before notifying listeners. */
class c_contact_query_transform_volume : public c_physlib_placed_query_volume
{
public:
	c_contact_query_transform_volume(c_contact_query_transform_info const *info);
	virtual ~c_contact_query_transform_volume();
	CONTACT_VOLUME_SLOTS

	PHYSLIB_REFERENCED_NEW(k_physlib_volume_allocation_tag)

	s_physlib_volume_pointer_array bodies;
};

CHECK_SIZE(c_contact_query_transform_volume, 0xd0);
CHECK_OFFSET(c_contact_query_transform_volume, bodies, 0xc0);

/* A box query gets its bounds from a description or directly from a pair of corners. */
class c_physlib_box_query_volume : public c_physlib_overlap_volume
{
public:
	byte bounds_padding[0x60 - 0x54]; /* Unused space before the 16-byte aligned corners. */
	s_physlib_query_volume_bounds bounds;
};

CHECK_OFFSET(c_physlib_box_query_volume, bounds, 0x60);

/* Puts the object with the smaller ID first in each pair. Sorts the pairs by the first
   object's ID, then the second's. The world assigns these IDs when it adds the objects. */
void __cdecl physlib_broadphase_prepare_pair_list(s_physlib_overlap_pair *pairs, long count);

#endif

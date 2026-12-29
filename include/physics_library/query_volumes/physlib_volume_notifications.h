/* Notifies query volumes (regions that track overlapping bodies) when broad phase pairs start or end,
   and rechecks a volume's overlaps after a collision filter change. The broad phase (the rough search
   for overlapping bounding boxes) filters new pairs but reports removals without checking the filter.
   Start with c_physlib_volume_pair_notifier for the pairs and c_physlib_volume_refilter for the recheck. */

#ifndef PHYSLIB_VOLUME_NOTIFICATIONS_H
#define PHYSLIB_VOLUME_NOTIFICATIONS_H

#include "pair_island_recorder.h"

/* Tells a volume whether to check if the body is already on its list.
   New pairs skip the duplicate check. Rechecking overlaps after a filter change enables it.
   Listeners still hear about a detected duplicate, but the volume never adds it again. */
struct s_physlib_overlap_check_flag
{
	bool value;

	s_physlib_overlap_check_flag(bool value_)
	{
		value = value_;
	}

	s_physlib_overlap_check_flag(s_physlib_overlap_check_flag const &other)
	{
		value = other.value;
	}
};

/* Refiltering passes two independent options in this form. The first requests the
   volume's on_overlap_refilter between removals and additions. The second
   requests a duplicate check on each addition. No volume in the game does anything in
   on_overlap_refilter. */
struct s_physlib_refilter_flag
{
	bool value;

	s_physlib_refilter_flag(bool value_)
	{
		value = value_;
	}
};

class c_physlib_volume_pair_body;

/* A view of a query volume's virtual functions, with the names of PHYSLIB_QUERY_VOLUME_METHODS
   (physlib_virtual_methods.h). The volume receives the other body on entry and exit. The first seven methods
   stand in for c_reference_object's methods and the volume's kind and bounds queries. */
class c_physlib_volume_overlap_receiver
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void kind_slot() {}
	virtual void get_bounds_slot() {}
	virtual void add_body(c_physlib_volume_pair_body *other, s_physlib_overlap_check_flag check_duplicates) {}
	virtual void remove_body(c_physlib_volume_pair_body *other) {}
};

/* A body's collidable (its collision record in the world) starts with the shape, key, placement and
   parent before the broad phase sweep handle. */
struct s_physlib_overlap_body_header
{
	long shape;
	long key; // -1 for a standalone shape.
	long placement;
	long parent; // Address of the enclosing body, or zero.
};

/* The broad phase stores a pointer to this handle in each pair. */
struct s_physlib_overlap_pair_endpoint
{
	long sweep_box_index;
	long object_id;
	long type; // k_physlib_broadphase_volume_kind (physlib_shape_owner.h) for a volume.
	long filter; // Collision filter key. The low five bits select the collision layer.
};

/* Each pair points to the endpoints embedded in the two bodies. The notifier uses these pointers to
   recover the bodies and find the volume handlers. */
class c_physlib_volume_pair_body : public s_physlib_overlap_body_header, public s_physlib_overlap_pair_endpoint
{
public:
	/* The owning world object. For a volume, the notifier calls its overlap methods directly. */
	c_physlib_volume_overlap_receiver *handler;
};

/* The sweep reports a pair of handles. Either or both can belong to volumes. */
struct s_physlib_volume_overlap_pair
{
	s_physlib_overlap_pair_endpoint *a;
	s_physlib_overlap_pair_endpoint *b;
};

/* The world installs this listener for broad phase pairs involving query volumes.
   Both callbacks take a pointer to an s_physlib_volume_overlap_pair. */
class c_physlib_volume_pair_notifier : public c_physlib_broadphase_pair_listener
{
public:
	static void *operator new(unsigned int size)
	{
		return g_physlib_block_allocator->allocate_block(size, k_pair_listener_tag);
	}
	virtual ~c_physlib_volume_pair_notifier();

	/* Tells each volume about the new pair without checking for a duplicate. */
	virtual void pair_added(void const *overlap);
	/* Tells each volume that the pair has ended, even if a listener refused the body on entry. */
	virtual void pair_removed(void const *overlap);
};

class c_physlib_overlap_query_volume;
class c_physlib_broad_phase_query;
struct s_physlib_volume_filter_owner;

/* This view of c_physlib_world has what a recheck needs. After a filter change the world checks each volume against
   the bodies in its bounds. */
class c_physlib_volume_refilter
{
public:
	char world_before_broad_phase[0xc4];
	c_physlib_broad_phase_query *broad_phase;
	char collision_dispatcher_and_tolerance[0xd0 - 0xc8];
	s_physlib_volume_filter_owner *filter_owner;
	char world_before_pair_capacity[0x234 - 0xd4];
	// The room in pairs for the results of the bounds query. Bounds updates use the smaller
	// update_pair_capacity, which follows it in the world.
	long pair_capacity;

	/* Rechecks bodies in the volume's bounds against the filter. The volume removes those that fail
	   and asks its listeners whether to admit those that pass. A transform volume skips bodies without
	   a shape. If both are volumes, each receives the result for the other.
	   If call_on_overlap_refilter is true, the volume receives on_overlap_refilter after removals and before
	   additions, even if the query finds no pairs. */
	void physlib_world_refilter_volume_overlaps(
		c_physlib_overlap_query_volume *volume, s_physlib_refilter_flag call_on_overlap_refilter = true);
};

#endif

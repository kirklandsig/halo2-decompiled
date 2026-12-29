/* Six volumes surround the physics world. A body entering one marks its component (the record that links an object
   to its bodies) outside and requests deletion of the owning object. On a distributed client (a client in a
   networked game whose host runs the simulation), objects linked to simulation entities (records that the host
   keeps alike on all machines) are only marked. */

#ifndef BOUNDARY_OVERLAP_LISTENER_H
#define BOUNDARY_OVERLAP_LISTENER_H

#include "globals.h"
#include "havok_reference.h"
#include "havok_volume_notifications.h"
#include "layout_checks.h"

class hkEntity;

enum { _havok_collidable_kind_rigid_body = 1 };
#define k_havok_component_outside_world_flag 1

// Describes a physics body or query volume for collision detection. The first 0x10 bytes hold the shape,
// key, placement and parent. The sweep box index and object ID follow. See s_havok_overlap_body_header
// and s_havok_overlap_pair_endpoint in havok_volume_notifications.h.
// The sweep box index is the index of the body's box in the broad phase, the rough search for overlapping
// bounding boxes (havok_axis_sweep.h).
// An island is a group of bodies simulated together. Each of its pairs points to the sweep box index
// at offset 0x10 in this record. The filter decides which other bodies this one can meet.
struct s_havok_overlap_body : s_havok_overlap_body_header, s_havok_overlap_pair_endpoint
{
	hkEntity *entity; /* The body itself if type is _havok_collidable_kind_rigid_body. */
};
CHECK_OFFSET(s_havok_overlap_body, sweep_box_index, 0x10);
CHECK_OFFSET(s_havok_overlap_body, type, 0x18);
CHECK_OFFSET(s_havok_overlap_body, entity, 0x20);

struct s_havok_boundary_overlap_event;
struct s_havok_overlap_removal_event;
class c_havok_world_destruction_subscription;
class c_havok_world_destruction_listener_list;

/* The world calls its registered listeners when it is destroyed. */
class c_havok_world_removal_listener
{
public:
	virtual ~c_havok_world_removal_listener() {}
	virtual void havok_on_world_destroyed(void *destroyed_world) = 0;
};

/* Boundary volumes call these methods as bodies enter and leave. */
class c_havok_overlap_callbacks
{
public:
	virtual void havok_boundary_on_overlap(s_havok_boundary_overlap_event *event) = 0;

	/* Clears the outside flag when the overlap ends. */
	virtual void havok_boundary_on_overlap_end(s_havok_overlap_removal_event *event) = 0;
};

/* The creator holds the first reference. */
class c_havok_overlap_listener_base : public c_havok_reference_counted
{
public:
	c_havok_overlap_listener_base() { reference_count = 1; }
};

/* Marks the component of a body that enters one of the six volumes and clears the mark when the body leaves.
   The constructor creates the volumes, adds them to the world and registers this listener for the destruction
   of the world. The world holds an extra reference until destruction. The six volumes share this listener. */
class c_havok_overlap_listener :
	public c_havok_overlap_listener_base,
	public c_havok_world_removal_listener,
	public c_havok_overlap_callbacks
{
public:
	enum { k_havok_boundary_memory_class = 0x10 };

	c_havok_overlap_listener(c_havok_world_destruction_subscription *owner_world);

	/* Removes this listener from the dying world and drops the world's reference to it. Finds the world through
	   its own pointer, not the argument. */
	virtual void havok_on_world_destroyed(void *destroyed_world);

	virtual void havok_boundary_on_overlap(s_havok_boundary_overlap_event *event);

	/* Clears the outside flag on the returning body's component, allowing it to record contacts again. */
	virtual void havok_boundary_on_overlap_end(s_havok_overlap_removal_event *event);

	union
	{
		c_havok_world_destruction_subscription *world;
		c_havok_world_destruction_listener_list *world_listener_list; /* The same world, seen as its list of listeners. */
	};

	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block,
			((c_havok_overlap_listener *)block)->allocation_size, k_havok_boundary_memory_class);
	}
};
CHECK_SIZE(c_havok_overlap_listener, 0x14);

#endif

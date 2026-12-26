/* Six volumes surround the physics world. A body entering one marks its component outside and
   requests deletion of the owning object. On a distributed client, objects linked to simulation
   entities are only marked. */

#ifndef BOUNDARY_OVERLAP_LISTENER_H
#define BOUNDARY_OVERLAP_LISTENER_H

#include "globals.h"
#include "havok_reference.h"
#include "layout_checks.h"

class hkEntity;

enum { _havok_collidable_kind_rigid_body = 1 };
#define k_havok_component_outside_world_flag 1

// The shape comes first. Island entries point 0x10 bytes into the body.
// For a rigid body, entity gives the owner of the shape.
struct s_havok_overlap_body
{
	byte unknown00[0x18];
	long type;
	long unknown1c;
	hkEntity *entity;
};

struct s_havok_boundary_overlap_event;
struct s_havok_overlap_removal_event;
class c_havok_boundary_world_view;
class c_havok_world_listener_list;

/* The world calls its registered listeners when it is destroyed. */
class c_havok_world_removal_listener
{
public:
	virtual ~c_havok_world_removal_listener() {}
	virtual void slot4(void *context) = 0;
};

typedef c_havok_world_removal_listener c_havok_world_destruction_listener;

/* Boundary volumes call these methods as bodies enter and leave. */
class c_havok_overlap_callbacks
{
public:
	virtual void havok_boundary_on_overlap(s_havok_boundary_overlap_event *event) = 0;

	/* Clears the outside flag when the overlap ends. */
	virtual void slot2(s_havok_overlap_removal_event *event) = 0;
};

/* The creator holds the first reference. */
class c_havok_overlap_listener_base : public c_havok_reference_counted
{
public:
	c_havok_overlap_listener_base() { reference_count = 1; }
};

#ifdef HAVOK_BOUNDARY_LISTENER_STORAGE
/* This view of c_havok_overlap_listener omits the callback bases during placement construction to match the original's code. */
class c_havok_overlap_listener_view
{
public:
	byte storage[0x14];
};
#endif

/* The world holds an extra reference until destruction. The six volumes share this listener. */
class c_havok_overlap_listener :
#ifdef HAVOK_BOUNDARY_LISTENER_STORAGE
	public c_havok_overlap_listener_view
#else
	public c_havok_overlap_listener_base,
	public c_havok_world_removal_listener,
	public c_havok_overlap_callbacks
#endif
{
public:
	enum { k_havok_boundary_memory_class = 0x10 };

	c_havok_overlap_listener(c_havok_boundary_world_view *owner_world);

#ifndef HAVOK_BOUNDARY_LISTENER_STORAGE
	/* Ignores context. Removes this listener from the dying world and drops the world's reference to it. */
	virtual void slot4(void *context);

	virtual void havok_boundary_on_overlap(s_havok_boundary_overlap_event *event);

	/* Clears the outside flag on the returning body's component, allowing it to record contacts again. */
	virtual void slot2(s_havok_overlap_removal_event *event);

	union
	{
		c_havok_boundary_world_view *world;
		c_havok_world_listener_list *library; /* The same world as seen by the detach callback. */
	};

	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block,
			((c_havok_overlap_listener *)block)->allocation_size, k_havok_boundary_memory_class);
	}
#endif
};
CHECK_SIZE(c_havok_overlap_listener, 0x14);

#endif

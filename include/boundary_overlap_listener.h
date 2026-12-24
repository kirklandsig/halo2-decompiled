// The listener that notices when a body leaves the physics world. It is told of overlaps with the volumes
// around the world, marks the body's component as outside the world and asks for its object to be deleted.
// Havok is a third-party physics library.
#ifndef BOUNDARY_OVERLAP_LISTENER_H
#define BOUNDARY_OVERLAP_LISTENER_H

#include "globals.h"
#include "havok_reference.h"

struct s_havok_boundary_overlap_event;
struct s_havok_overlap_removal_event;
class c_havok_boundary_world_view;
class c_havok_world_listener_list;

class c_havok_world_removal_listener
{
public:
	virtual ~c_havok_world_removal_listener() {}
	// called when the world is destroyed
	virtual void slot4(void *context) = 0;
};

typedef c_havok_world_removal_listener c_havok_world_destruction_listener;

class c_havok_overlap_callbacks
{
public:
	virtual void havok_boundary_on_overlap(s_havok_boundary_overlap_event *event) = 0;
	// called when an overlap ends; the listener below takes the mark of being outside away again
	virtual void slot2(s_havok_overlap_removal_event *event) = 0;
};

class c_havok_overlap_listener_base : public c_havok_reference_counted
{
public:
	c_havok_overlap_listener_base() { reference_count = 1; }
};

// The world-removal listener is at +8, and the overlap listener is at +0xc.
class c_havok_overlap_listener : public c_havok_overlap_listener_base, public c_havok_world_removal_listener, public c_havok_overlap_callbacks
{
public:
	c_havok_overlap_listener(c_havok_boundary_world_view *world);
	virtual void slot4(void *context);
	virtual void havok_boundary_on_overlap(s_havok_boundary_overlap_event *event);
	virtual void slot2(s_havok_overlap_removal_event *event);

	union { c_havok_boundary_world_view *world; c_havok_world_listener_list *library; };

	static void operator delete(void *block)
	{
		// The slot that is named allocate releases a block in this allocator.
		g_havok_memory_allocator->allocate((long)block, ((c_havok_overlap_listener *)block)->allocation_size, 0x10);
	}
};

#endif

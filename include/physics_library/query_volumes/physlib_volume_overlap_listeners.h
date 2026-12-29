/* A query volume asks its listeners whether to admit a body and tells them when the overlap ends. This
   view lets the world boundary code register listeners while using its own box description. */

#ifndef PHYSLIB_VOLUME_OVERLAP_LISTENERS_H
#define PHYSLIB_VOLUME_OVERLAP_LISTENERS_H

#include "physlib_world_object.h"
#include "physlib_growable_array.h"

/* The volume stores listener pointers here. The high bit of capacity_and_flags marks storage the array does not own. */
struct s_physlib_listener_array
{
	void **data;
	long size;
	long capacity_and_flags;
};

/* The boundary code uses this view to subscribe to the volume. */
class c_physlib_overlap_volume_view : public c_physlib_world_object
{
public:
	s_physlib_listener_array overlap_listeners;

	/* listener points to the entry and exit callbacks, as in c_physlib_overlap_callbacks
	   (boundary_overlap_listener.h). The volume appends it without a duplicate check.
	   The newest listener hears each event first.
	   Each listener can change the previous listener's answer about admitting a body. */
	void physlib_volume_add_overlap_listener(void *listener);
};
#endif

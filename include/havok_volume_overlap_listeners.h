#ifndef HAVOK_VOLUME_OVERLAP_LISTENERS_H
#define HAVOK_VOLUME_OVERLAP_LISTENERS_H
#include "havok_world_object.h"
#include "havok_growable_array.h"
// Prefix needed by listener append. Avoid importing unrelated description
// classes into the game's already-defined bounds-description translation unit.
struct s_havok_listener_array
{
	void **data;
	long size;
	long capacity_and_flags;
};
class c_havok_overlap_volume_view : public c_havok_world_object
{
public:
	s_havok_listener_array overlap_listeners;
	void havok_volume_add_overlap_listener(void *listener);
};
#endif

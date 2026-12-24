#ifndef HAVOK_VOLUME_OVERLAP_LISTENERS_H
#define HAVOK_VOLUME_OVERLAP_LISTENERS_H
#include "world_object_30b340.h"
#include "growable_array_2d91d0.h"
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

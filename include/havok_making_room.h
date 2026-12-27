/* When the physics world is full, havok_enforce_entity_limit sends objects away until there is room. The console repeats
   its last attempt for ever if nothing may go. The world can hold more bodies, so in the PC version they stay. */

#ifndef HAVOK_MAKING_ROOM_H
#define HAVOK_MAKING_ROOM_H

#include "port_differences.h"

#if GAME_BUILD

extern long g_havok_world_entity_count;

/* A copy of another machine's object is only built anew when it is sent away. That makes no room, and its new bodies come
   back to the same place: hence is_running, and a limit for attempts after which the world is as full as before. */
class c_havok_making_room
{
public:
	c_havok_making_room() : was_running(is_running()), rebuild_count(0) { is_running() = true; }
	~c_havok_making_room() { is_running() = was_running; }

	bool is_nested() const { return was_running; }

	/* Call before an attempt and after one that sent something away. */
	void begin_attempt() { count_before = g_havok_world_entity_count; }
	bool is_stuck()
	{
		enum { k_rebuild_limit = 32 };
		return g_havok_world_entity_count >= count_before && ++rebuild_count == k_rebuild_limit;
	}

private:
	static bool &is_running()
	{
		static bool running;
		return running;
	}

	bool was_running;
	long rebuild_count;
	long count_before;
};

#endif

#endif

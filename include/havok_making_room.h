/* This class stops nested attempts to make room in the PC physics world and limits attempts that make no room.
   havok_enforce_entity_limit sends objects away when the world is full. The console repeats its last attempt
   forever if nothing may go. The PC world can hold more bodies, so the remaining objects stay. */

#ifndef HAVOK_MAKING_ROOM_H
#define HAVOK_MAKING_ROOM_H

#include "port_differences.h"

#if GAME_BUILD

extern long g_havok_world_entity_count;

/* Evicting a copy of an object controlled by another machine rebuilds it with fixed motion.
   Its new bodies go back into the same world. Inserting them can start another attempt to make room.
   is_running prevents that nested attempt. The rebuild limit stops repeated attempts that leave
   the world as full as before. */
class c_havok_making_room
{
public:
	c_havok_making_room() : was_running(is_running()), rebuild_count(0) { is_running() = true; }
	~c_havok_making_room() { is_running() = was_running; }

	bool is_nested() const { return was_running; }

	/* Record the entity count with begin_attempt before each eviction attempt.
	   Call is_stuck only when havok_evict_object returns true. This includes rebuilding
	   a client copy with fixed motion.
	   is_stuck returns true on the 32nd such attempt that leaves the entity count
	   unchanged or higher. A decrease does not reset the count of these attempts. */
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

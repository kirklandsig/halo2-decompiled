/* This guard keeps physlib_enforce_entity_limit from searching without end on the PC, and from starting one
   search inside another.
   An entity is a body in the physics world. To evict an object is to take its bodies out of that world and
   request its deletion. A local copy of an object that another machine controls is rebuilt with fixed motion instead.
   At 850 entities, insertion tries to reduce the count to 846 or fewer.
   If nothing qualifies, the console repeats the last search forever. The PC stops on failure
   or after 32 successful evictions that make no room. Its larger world permits insertion anyway. */

#ifndef PHYSLIB_MAKING_ROOM_H
#define PHYSLIB_MAKING_ROOM_H

#include "port_differences.h"

#if GAME_BUILD

extern long g_physlib_world_entity_count;

/* Marks that an eviction search is running and counts the evictions that make no room.
   Create the guard at the start of the search and return if is_nested() is true. The guard restores the
   previous search state on exit.
   Searches can nest because evicting a local copy of an object controlled by another machine rebuilds it with
   fixed motion. Reinserting its bodies can start another search or leave the world as full as before. */
class c_physlib_making_room
{
public:
	c_physlib_making_room() : was_running(is_running()), attempts_without_progress(0) { is_running() = true; }
	~c_physlib_making_room() { is_running() = was_running; }

	bool is_nested() const { return was_running; }

	/* Record the entity count before each eviction attempt.
	   is_stuck returns true on the 32nd successful eviction that leaves the entity count
	   unchanged or higher. A decrease does not reset the count of these attempts.
	   Call is_stuck only when physlib_evict_object returns true. This includes rebuilding
	   a client copy with fixed motion. */
	void begin_attempt() { count_before = g_physlib_world_entity_count; }
	bool is_stuck()
	{
		enum { k_attempts_without_progress_limit = 32 };
		return g_physlib_world_entity_count >= count_before &&
			++attempts_without_progress == k_attempts_without_progress_limit;
	}

private:
	static bool &is_running()
	{
		static bool running;
		return running;
	}

	bool was_running;
	long attempts_without_progress;
	long count_before;
};

#endif

#endif

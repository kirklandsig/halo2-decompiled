/* This guard helps havok_enforce_entity_limit prevent nested eviction searches on the PC.
   At 850 entities, insertion tries to reduce the count to 846 or fewer.
   If nothing qualifies, the console repeats the last search forever. The PC stops on failure
   or after 32 successful evictions that make no room. Its larger world permits insertion anyway. */

#ifndef HAVOK_MAKING_ROOM_H
#define HAVOK_MAKING_ROOM_H

#include "port_differences.h"

#if GAME_BUILD

extern long g_havok_world_entity_count;

/* Evicting a local copy of an object controlled by another machine rebuilds it with fixed motion.
   Reinserting its bodies can start another search or leave the world as full as before.
   Return if is_nested() is true. The guard restores the previous search state on exit. */
class c_havok_making_room
{
public:
	c_havok_making_room() : was_running(is_running()), attempts_without_progress(0) { is_running() = true; }
	~c_havok_making_room() { is_running() = was_running; }

	bool is_nested() const { return was_running; }

	/* Record the entity count before each eviction attempt.
	   is_stuck returns true on the 32nd successful eviction that leaves the entity count
	   unchanged or higher. A decrease does not reset the count of these attempts.
	   Call is_stuck only when havok_evict_object returns true. This includes rebuilding
	   a client copy with fixed motion. */
	void begin_attempt() { count_before = g_havok_world_entity_count; }
	bool is_stuck()
	{
		enum { k_attempts_without_progress_limit = 32 };
		return g_havok_world_entity_count >= count_before &&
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

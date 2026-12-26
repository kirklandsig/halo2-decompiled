// @flags /O2 /GL- /GX
// The narrow phase tests overlapping pairs for contacts. The ordinary pass sends only nonempty
// contact lists to the pair's handler. The world can also request a search for the time of contact.
// Start at havok_island_detect_collisions, at the end.
#include "havok_contact_stack_storage.h"
#include "havok_timer_marks.h"
#include "havok_island_step.h"
#include "havok_collision_listeners.h"
#include "havok_collidable_body.h"

#define k_collidable_endpoint_offset ((int)sizeof(s_havok_collidable_body))

__forceinline void havok_narrow_phase_add_timer(char const *label)
{
	s_havok_timer_mark *mark = (s_havok_timer_mark *)g_havok_timing_buffer_cursor;
	bool const room = (char *)mark < g_havok_timing_buffer_limit;
	if (room)
	{
		mark->label = label;
		unsigned long time;
		__asm
		{
			rdtsc
			mov time, eax
		}
		mark->time = time;
		g_havok_timing_buffer_cursor = (char *)(mark + 1);
	}
}

struct s_havok_narrow_phase_output
{
	s_havok_contact_scratch_array *results;
};

struct s_havok_narrow_phase_collidable;

class c_havok_pair_contact_listener
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void handle(s_havok_narrow_phase_collidable *collidable_a, s_havok_narrow_phase_collidable *collidable_b, void const *input, s_havok_narrow_phase_output *contacts) {}
};

class c_havok_narrow_phase_agent
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void find_contacts(s_havok_narrow_phase_collidable *collidable_a, s_havok_narrow_phase_collidable *collidable_b, void const *input, s_havok_narrow_phase_output *contacts) {}

	long size_and_reference_count;
	c_havok_pair_contact_listener *handler;
};

// Each endpoint points 16 bytes into its collidable.
struct s_havok_narrow_phase_pair
{
	char *first;
	char *second;
	c_havok_narrow_phase_agent *agent;
	long search_step;
};

struct s_havok_narrow_phase_settings
{
	char unknown0[0x23e];
	bool uses_contact_time_search;
};

// Finds contacts at the bodies' current poses and sends each nonempty list to the pair's handler.
// Skips pairs without agents and reuses the same contact buffer for all pairs.
// @retail 0x317c00
void c_havok_island_collision_detection::havok_narrow_phase_collide_pairs(void const *input)
{
	havok_narrow_phase_add_timer("TtNarrowPhase");
	{
		__declspec(align(16)) s_havok_narrow_phase_output contacts;
		s_havok_stack_contact_array results(k_initial_contact_buffer_capacity);
		s_havok_narrow_phase_pair *pair = pairs;
		int const count = pair_count;
		contacts.results = &results;
		for (int index = count - 1; index >= 0; index--, pair++)
		{
			if (pair->agent != 0)
			{
				contacts.results->size = 0;
				// The shape and placement precede each endpoint in its collidable.
				s_havok_narrow_phase_collidable *collidable_a =
					(s_havok_narrow_phase_collidable *)(pair->first - k_collidable_endpoint_offset);
				s_havok_narrow_phase_collidable *collidable_b =
					(s_havok_narrow_phase_collidable *)(pair->second - k_collidable_endpoint_offset);
				pair->agent->find_contacts(collidable_a, collidable_b, input, &contacts);
				if (contacts.results->size != 0)
				{
					pair->agent->handler->handle(collidable_a, collidable_b, input, &contacts);
				}
			}
		}
	}
	havok_narrow_phase_add_timer("Et");
}

// Finds overlapping pairs in the broad phase, then checks them for contacts.
// The world selects either a search for the time of contact or a test at the current poses.
// Overflow tracking covers both the broad phase and the selected narrow phase. A change in
// overflow memory use marks the island for recovery.
// @retail 0x317d30
void c_havok_island_collision_detection::havok_island_detect_collisions(void const *broadphase, void const *input)
{
	havok_collision_detection_begin_tracking(this);
	havok_broad_phase_sweep_island(broadphase, input);
	if (world->uses_contact_time_search)
	{
		havok_narrow_phase_search_pairs(input);
	}
	else
	{
		havok_narrow_phase_collide_pairs(input);
	}
	havok_collision_detection_end_tracking((s_havok_island_overflow_state *)this);
}

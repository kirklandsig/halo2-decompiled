// @flags /O2 /GL- /GX
// The ordinary narrow phase sends only nonempty contact lists to the pair's handler.
// The alternative pass in havok_contact_time_search.cpp also delivers empty results.
#include "havok_contact_stack_storage.h"
#include "havok_timer_marks.h"
#include "havok_collision_listeners.h"

#define k_collidable_endpoint_offset 0x10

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

	long field_4;
	c_havok_pair_contact_listener *handler;
};

// Each endpoint points 16 bytes into its collidable.
struct s_havok_narrow_phase_pair
{
	char *a;
	char *b;
	c_havok_narrow_phase_agent *agent;
	long search_step;
};

struct s_havok_narrow_phase_settings
{
	char unknown0[0x23e];
	bool uses_contact_time_search;
};

class c_havok_island_collision_detection
{
public:
	char unknown0[0x20];
	s_havok_narrow_phase_settings *world;
	char unknown24[0x68 - 0x24];
	s_havok_narrow_phase_pair *pairs;
	long pair_count;

	void havok_broad_phase_sweep_island(void const *broadphase, void const *input);
	void havok_narrow_phase_search_pairs(void const *input);
	void havok_narrow_phase_collide_pairs(void const *input);
	void havok_island_detect_collisions(void const *broadphase, void const *input);
};

// This pass skips pairs without agents and tests the others at their current poses.
// All pairs reuse one 16-byte aligned output record and a buffer initially holding 64 contacts.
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
				s_havok_narrow_phase_collidable *collidable_a = (s_havok_narrow_phase_collidable *)(pair->a - k_collidable_endpoint_offset);
				s_havok_narrow_phase_collidable *collidable_b = (s_havok_narrow_phase_collidable *)(pair->b - k_collidable_endpoint_offset);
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

// Overflow tracking covers both the broad phase and the selected narrow phase. A change in
// overflow memory use marks the island for recovery.
// @retail 0x317d30
void c_havok_island_collision_detection::havok_island_detect_collisions(void const *broadphase, void const *input)
{
	havok_narrow_phase_track(this);
	havok_broad_phase_sweep_island(broadphase, input);
	if (world->uses_contact_time_search)
	{
		havok_narrow_phase_search_pairs(input);
	}
	else
	{
		havok_narrow_phase_collide_pairs(input);
	}
	havok_narrow_phase_end_tracking((s_havok_island_overflow_state *)this);
}

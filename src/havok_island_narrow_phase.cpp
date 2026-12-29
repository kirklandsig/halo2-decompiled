// @flags /O2 /GL- /GX
// The narrow phase tests overlapping pairs for contacts. The ordinary pass sends only nonempty
// contact lists to the pair's contact manager, the object that handles its contacts.
// The world can instead request a search for the time of contact, in havok_contact_time_search.cpp.
// Start at havok_island_detect_collisions, at the end.
#include "havok_contact_stack_storage.h"
#include "havok_timer_marks.h"
#include "havok_island_step.h"
#include "havok_collision_listeners.h"
#include "havok_collidable_body.h"

// A pair points to each collidable's bounding box index in the broad phase.
// The index follows the shape, key, placement and parent.
#define k_collidable_endpoint_offset ((int)sizeof(s_havok_collidable_body))

// Records a timing mark if the buffer has room. havok_timer_marks.h explains the labels.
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

// The collision output that the agents append contacts to, s_havok_collision_output elsewhere.
struct s_havok_narrow_phase_output
{
	s_havok_contact_scratch_array *results;
};

struct s_havok_narrow_phase_collidable;

// The start of a contact manager's virtual table, as in c_havok_simple_contact_manager.
// processed takes the contacts that the agent of a pair found in this step.
class c_havok_narrow_phase_contact_manager
{
public:
	virtual void destructor_slot() {}
	virtual void add_slot() {}
	virtual void remove_slot() {}
	virtual void processed(s_havok_narrow_phase_collidable *collidable_a, s_havok_narrow_phase_collidable *collidable_b, void const *input, s_havok_narrow_phase_output *contacts) {}
};

// The collision agent of a pair finds the contacts between its two shapes. This is the start of its virtual
// table, as in c_shape_pair_queries, and its contact manager.
class c_havok_narrow_phase_agent
{
public:
	virtual void destructor_slot() {}
	virtual void get_penetrations_slot() {}
	virtual void get_closest_points_slot() {}
	virtual void cast_pair_slot() {}
	virtual void find_contacts(s_havok_narrow_phase_collidable *collidable_a, s_havok_narrow_phase_collidable *collidable_b, void const *input, s_havok_narrow_phase_output *contacts) {}

	long size_and_reference_count;
	c_havok_narrow_phase_contact_manager *contact_manager;
};

// One of the island's overlapping pairs, s_havok_island_agent_entry in havok_simulation_island.h.
// Each endpoint points 16 bytes into its collidable.
struct s_havok_narrow_phase_pair
{
	char *first;
	char *second;
	c_havok_narrow_phase_agent *agent;
	long search_step;
};

// The part of the world that selects the narrow phase. c_havok_world calls the flag is_contact_threshold_enabled.
struct s_havok_narrow_phase_settings
{
	char unknown0[0x23e];
	bool uses_contact_time_search;
};

// Finds contacts at the bodies' current poses and sends each nonempty list to the pair's contact manager.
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
					pair->agent->contact_manager->processed(collidable_a, collidable_b, input, &contacts);
				}
			}
		}
	}
	havok_narrow_phase_add_timer("Et");
}

// Finds overlapping pairs in the broad phase, then checks them for contacts.
// The world selects either a search for the time of contact or a test at the current poses.
// Overflow memory is extra memory that physics borrows when its main pool runs short. Tracking covers both the
// broad phase and the selected narrow phase. A change in overflow memory use marks the island for recovery.
// havok_recover_pending_islands can then freeze or remove objects to free memory.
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

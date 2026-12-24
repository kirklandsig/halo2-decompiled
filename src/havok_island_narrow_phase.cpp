// @flags /O2 /GL- /GX
// The narrow phase tests overlapping pairs for contacts and sends each nonempty result to
// the pair's handler. The world can also request a search for the time of contact.
#include "havok_referenced_objects.h"
#include "havok_timer_marks.h"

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

struct s_havok_contact_buffer_entry
{
	char bytes[0x30];
};

struct s_havok_contact_scratch_array
{
	s_havok_contact_buffer_entry *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_contact_scratch_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_contact_scratch_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_contact_buffer_entry), 0x12);
		}
	}
};

struct s_havok_stack_contact_array : s_havok_contact_scratch_array
{
	s_havok_contact_buffer_entry *stack_block;
	long stack_capacity;

	// havok_contact_stack_storage.cpp allocates 48-byte entries from the allocator's stack.
	s_havok_stack_contact_array(long capacity);
	~s_havok_stack_contact_array();
};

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
	virtual void handle(s_havok_narrow_phase_collidable *a, s_havok_narrow_phase_collidable *b, void const *input, s_havok_narrow_phase_output *contacts) {}
};

class c_havok_narrow_phase_agent
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void find_contacts(s_havok_narrow_phase_collidable *a, s_havok_narrow_phase_collidable *b, void const *input, s_havok_narrow_phase_output *contacts) {}

	long field_4;
	c_havok_pair_contact_listener *handler;
};

// Each endpoint points 16 bytes into its collidable.
struct s_havok_narrow_phase_pair
{
	char *a;
	char *b;
	c_havok_narrow_phase_agent *agent;
	long field_c;
};

struct s_havok_narrow_phase_settings
{
	char unknown0[0x23e];
	bool uses_contact_time_search;
};

class c_havok_island_narrow_phase
{
public:
	char unknown0[0x20];
	s_havok_narrow_phase_settings *world;
	char unknown24[0x68 - 0x24];
	s_havok_narrow_phase_pair *pairs;
	long pair_count;

	void havok_broad_phase_sweep_island(void const *step, void const *input);
	void havok_narrow_phase_search_pairs(void const *input);
	void havok_narrow_phase_collide_pairs(void const *input);
	void havok_island_detect_collisions(void const *step, void const *input);
};

// The timed pass skips pairs without agents. It reuses a 16-byte aligned output record and
// a buffer with room for 64 contacts initially.
// @retail 0x317c00
void c_havok_island_narrow_phase::havok_narrow_phase_collide_pairs(void const *input)
{
	havok_narrow_phase_add_timer("TtNarrowPhase");
	{
		__declspec(align(16)) s_havok_narrow_phase_output contacts;
		s_havok_stack_contact_array results(0x40);
		s_havok_narrow_phase_pair *pair = pairs;
		int const count = pair_count;
		contacts.results = &results;
		for (int index = count - 1; index >= 0; index--, pair++)
		{
			if (pair->agent != 0)
			{
				contacts.results->size = 0;
				s_havok_narrow_phase_collidable *a = (s_havok_narrow_phase_collidable *)(pair->a - 0x10);
				s_havok_narrow_phase_collidable *b = (s_havok_narrow_phase_collidable *)(pair->b - 0x10);
				pair->agent->find_contacts(a, b, input, &contacts);
				if (contacts.results->size != 0)
				{
					pair->agent->handler->handle(a, b, input, &contacts);
				}
			}
		}
	}
	havok_narrow_phase_add_timer("Et");
}

struct s_havok_island_overflow_state;
void __cdecl havok_narrow_phase_track(void *context);
void __cdecl havok_narrow_phase_end_tracking(s_havok_island_overflow_state *state);

// Overflow tracking covers both the broad phase and the selected narrow phase. A change in
// overflow memory use marks the island for recovery.
// @retail 0x317d30
void c_havok_island_narrow_phase::havok_island_detect_collisions(void const *step, void const *input)
{
	havok_narrow_phase_track(this);
	havok_broad_phase_sweep_island(step, input);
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

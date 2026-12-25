// @flags /O2 /GL- /GX
// The island's narrow phase searches for a time when two moving bodies have contacts that
// meet the separation tolerance. It samples the pair at each trial time.
#include <math.h>
#include "havok_referenced_objects.h"
#include "havok_timer_marks.h"

// Motion times are fractions of a step. The second argument to move_to_time is the step length in seconds.
class c_havok_contact_search_motion
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void slot_12() {}
	virtual void slot_13() {}
	virtual void slot_14() {}
	virtual void slot_15() {}
	virtual void slot_16() {}
	virtual void slot_17() {}
	virtual void slot_18() {}
	virtual void slot_19() {}
	virtual void slot_20() {}
	virtual void slot_21() {}
	virtual void slot_22() {}
	virtual void slot_23() {}
	virtual void slot_24() {}
	virtual void slot_25() {}
	virtual void slot_26() {}
	virtual void slot_27() {}
	virtual void slot_28() {}
	virtual void move_to_time(float time, float step_length) {}

	char unknown04[0x78];
	float time;
};

struct s_havok_contact_search_body
{
	char unknown00[0x3c];
	c_havok_contact_search_motion *motion;
};

// The collector takes a pointer 16 bytes before the pair member.
// The body pointer lies 16 bytes past the start of the member.
struct s_havok_contact_pair_member
{
	char unknown00[0x10];
	s_havok_contact_search_body *body;
};

struct s_havok_contact_search_input
{
	char unknown00[0x10];
	float step_length;
};

struct s_havok_contact_distance_sample
{
	char unknown00[0xc];
	float distance;
	char unknown10[0x20];
};

struct s_havok_contact_sample_list
{
	s_havok_contact_distance_sample *data;
	long size;
};

struct s_havok_contact_search_output
{
	s_havok_contact_sample_list *contacts;
};

class c_havok_pair_contact_receiver
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void handle(void *first, void *second, s_havok_contact_search_input *input, s_havok_contact_search_output *output) {}
};

class c_havok_timed_contact_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void collect(void *first, void *second, s_havok_contact_search_input *input, s_havok_contact_search_output *output) {}

	long field_4;
	c_havok_pair_contact_receiver *handler;
};

struct s_havok_timed_collision_pair
{
	s_havok_contact_pair_member *first;
	s_havok_contact_pair_member *second;
	c_havok_timed_contact_collector *collector;
	long search_step;
};

struct s_havok_contact_search_state
{
	char unknown00[0xc];
	long mode;
	float tolerance;
};

struct s_havok_contact_search_world
{
	char unknown00[0x244];
	float base_separation_tolerance;
	float tolerance_increment;
	float smallest_step;
	char unknown250[4];
	s_havok_contact_search_state *state;
};

class c_havok_contact_time_search
{
public:
	void havok_pair_search_contact_time(s_havok_contact_search_input *input, s_havok_timed_collision_pair *pair, s_havok_contact_search_output *output, float tolerance);

	// A result of 0 means the search stopped or a distance fell below tolerance.
	// A result of 1 means all contacts pass. An empty list gives 2 while the search is active.
	__forceinline long classify(s_havok_contact_search_output const *output, float tolerance)
	{
		if (world->state->mode == 0)
		{
			return 0;
		}
		long result = 2;
		for (long index = 0; index < output->contacts->size; index++)
		{
			if (output->contacts->data[index].distance < tolerance)
			{
				return 0;
			}
			result = 1;
		}
		return result;
	}

	char unknown00[0x20];
	s_havok_contact_search_world *world;
};

// An empty list returns the largest finite float, so it clears the previous step's tolerance.
// @retail 0x3163c0
static float __cdecl havok_contacts_minimum_distance(s_havok_contact_search_output const *output)
{
	float smallest = 3.40282347e+38f;
	for (long index = 0; index < output->contacts->size; index++)
	{
		if (output->contacts->data[index].distance < smallest)
		{
			smallest = output->contacts->data[index].distance;
		}
	}
	return smallest;
}

// If the bodies have reached different times, first rewind the later body and search the gap if needed.
// The search halves the step until it finds acceptable contacts or the step reaches or falls below
// the minimum. Only a final classification of 0 marks the pair with -3 and retries at tolerance -1000.
// @retail 0x316460
void c_havok_contact_time_search::havok_pair_search_contact_time(s_havok_contact_search_input *input, s_havok_timed_collision_pair *pair, s_havok_contact_search_output *output, float tolerance)
{
	c_havok_contact_search_motion *first = pair->first->body->motion;
	c_havok_contact_search_motion *second = pair->second->body->motion;
	float const reached_a = first->time;
	float const reached_b = second->time;
	float const earliest = reached_a < reached_b ? reached_a : reached_b;
	if (reached_a != reached_b)
	{
		c_havok_contact_search_motion *later = reached_a > reached_b ? first : second;
		later->move_to_time(earliest, input->step_length);
		output->contacts->size = 0;
		world->state->mode = 2;
		world->state->tolerance = tolerance;
		pair->collector->collect((char *)pair->first - 0x10, (char *)pair->second - 0x10, input, output);
		switch (classify(output, tolerance))
		{
		case 1:
			return;
		case 2:
			{
				float step = (float)fabs(reached_a - reached_b) * 0.5f;
				float time = earliest + step;
				while (step > world->smallest_step)
				{
					later->move_to_time(time, input->step_length);
					output->contacts->size = 0;
					world->state->mode = 2;
					world->state->tolerance = tolerance;
					pair->collector->collect((char *)pair->first - 0x10, (char *)pair->second - 0x10, input, output);
					switch (classify(output, tolerance))
					{
					case 0:
						step *= 0.5f;
						time -= step;
						break;
					case 1:
						return;
					case 2:
						step *= 0.5f;
						time += step;
						break;
					}
				}
				if (classify(output, tolerance) == 0)
				{
					later->move_to_time(earliest, input->step_length);
					pair->search_step = -3;
					output->contacts->size = 0;
					world->state->mode = 2;
					world->state->tolerance = -1000.0f;
					pair->collector->collect((char *)pair->first - 0x10, (char *)pair->second - 0x10, input, output);
					return;
				}
			}
			break;
		}
	}
	// Now move both bodies together. Search earlier for more separation and later for missing contacts.
	float time = (first->time < second->time ? first->time : second->time) * 0.5f;
	float step = time;
	while (step > world->smallest_step)
	{
		first->move_to_time(time, input->step_length);
		second->move_to_time(time, input->step_length);
		world->state->mode = 2;
		world->state->tolerance = tolerance;
		output->contacts->size = 0;
		pair->collector->collect((char *)pair->first - 0x10, (char *)pair->second - 0x10, input, output);
		switch (classify(output, tolerance))
		{
		case 0:
			step *= 0.5f;
			time -= step;
			break;
		case 1:
			return;
		case 2:
			step *= 0.5f;
			time = step + time;
			break;
		}
	}
	if (step <= world->smallest_step)
	{
		if (classify(output, tolerance) == 0)
		{
			pair->search_step = -3;
			first->move_to_time(reached_a, input->step_length);
			second->move_to_time(reached_b, input->step_length);
			world->state->tolerance = -1000.0f;
			output->contacts->size = 0;
			pair->collector->collect((char *)pair->first - 0x10, (char *)pair->second - 0x10, input, output);
		}
	}
}

struct s_havok_contact_buffer_entry
{
	char bytes[0x30];
};

// The stack array starts with 48 bytes per contact and can grow into a separately allocated block.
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

	s_havok_stack_contact_array(long capacity);
	~s_havok_stack_contact_array();
};

class c_havok_island_collision_detection : public c_havok_contact_time_search
{
public:
	char unknown24[0x68 - 0x24];
	s_havok_timed_collision_pair *pairs;
	long pair_count;

	void havok_narrow_phase_search_pairs(void const *input);
};

// Each pair's result counts steps. A failed test advances the search by one step, while a pair that
// also clears the previous threshold moves back one step. Negative results bypass the time search.
// The pair's handler receives the contacts from the last collection.
// @retail 0x317950
void c_havok_island_collision_detection::havok_narrow_phase_search_pairs(void const *input)
{
	s_havok_timer_mark *mark = (s_havok_timer_mark *)g_havok_timing_buffer_cursor;
	bool const room = (char *)mark < g_havok_timing_buffer_limit;
	if (room)
	{
		mark->label = "TtNarrowPhase";
		unsigned long time;
		__asm
		{
			rdtsc
			mov time, eax
		}
		mark->time = time;
		g_havok_timing_buffer_cursor = (char *)(mark + 1);
	}
	{
		s_havok_contact_search_output output;
		s_havok_stack_contact_array results(0x40);
		// The count and pair list are read after allocation to match the original's code.
		int const count = pair_count;
		s_havok_timed_collision_pair *pair = pairs;
		output.contacts = (s_havok_contact_sample_list *)&results;
		for (int index = count - 1; index >= 0; index--, pair++)
		{
			if (pair->collector != 0)
			{
				output.contacts->size = 0;
				long tolerance_step = pair->search_step;
				if (tolerance_step >= 0)
				{
					float separation_tolerance = tolerance_step * world->tolerance_increment + world->base_separation_tolerance;
					world->state->mode = 2;
					world->state->tolerance = separation_tolerance;
					{
						// The second body is read first to match the original's code.
						void *body_b = (char *)pair->second - 0x10;
						void *body_a = (char *)pair->first - 0x10;
						s_havok_contact_search_input *query = (s_havok_contact_search_input *)input;
						s_havok_contact_search_output *out = &output;
						pair->collector->collect(body_a, body_b, query, out);
					}
					if (classify(&output, separation_tolerance) != 0)
					{
						if (pair->search_step > 0)
						{
							long earlier = pair->search_step - 1;
							float previous_tolerance = earlier * world->tolerance_increment + world->base_separation_tolerance;
							if (havok_contacts_minimum_distance(&output) > previous_tolerance)
							{
								pair->search_step = earlier;
							}
						}
					}
					else
					{
						pair->search_step++;
						separation_tolerance += world->tolerance_increment;
						havok_pair_search_contact_time((s_havok_contact_search_input *)input, pair, &output, separation_tolerance);
					}
				}
				else
				{
					world->state->mode = 2;
					world->state->tolerance = -1000.0f;
					{
						void *body_b = (char *)pair->second - 0x10;
						void *body_a = (char *)pair->first - 0x10;
						s_havok_contact_search_input *query = (s_havok_contact_search_input *)input;
						s_havok_contact_search_output *out = &output;
						pair->collector->collect(body_a, body_b, query, out);
					}
					// Only pairs marked -2 restart when the zero tolerance test passes.
					if (pair->search_step == -2 && classify(&output, 0.0f) != 0)
					{
						pair->search_step = 0;
					}
				}
				{
					c_havok_pair_contact_receiver *handler = pair->collector->handler;
					void *body_b = (char *)pair->second - 0x10;
					void *body_a = (char *)pair->first - 0x10;
					s_havok_contact_search_input *query = (s_havok_contact_search_input *)input;
					s_havok_contact_search_output *out = &output;
					handler->handle(body_a, body_b, query, out);
				}
			}
		}
	}
	havok_timer_try_append("Et");
}

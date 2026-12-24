// @flags /O2 /GL- /GX
// Havok (third-party physics library): searching for the time at which two
// moving bodies first come within a tolerance. Both bodies are moved to a
// common time and their contacts collected again; the time is then halved
// back and forth until the step falls below the world's smallest step. When
// no time leaves them clear, the pair is marked and its contacts are
// collected once more with a very low tolerance. (Not in
// src/havok_island_action_removal.cpp beside it.) With it, the smallest distance among
// collected contacts, and the narrow phase that runs the search for each pair
// (src/havok_island_narrow_phase.cpp has the other).
#include <math.h>
#include "havok_referenced_objects.h"
#include "havok_timer_marks.h"

// a body's motion: its time, and the slot that moves it to another time of
// the step (0x31b700: the time as a fraction of
// the step, and the step's length in seconds; both floats, which matters on
// ARM64, where floats and integers travel in different registers)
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

// a pair's member: its body, 0x10 bytes into the object the collector takes
struct s_havok_contact_pair_member
{
	char unknown00[0x10];
	s_havok_contact_search_body *body;
};

struct s_havok_contact_search_input
{
	char unknown00[0x10];
	// the step's length in seconds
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

// takes the contacts collected for a pair
class c_havok_pair_contact_receiver
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void handle(void *first, void *second, s_havok_contact_search_input *input, s_havok_contact_search_output *output) {}
};

// collects a pair's contacts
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
	long result;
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
	// the time of a pair's first step, and the length of one step
	float first_step_time;
	float step_length;
	float smallest_step;
	char unknown250[4];
	s_havok_contact_search_state *state;
};

class c_havok_contact_time_search
{
public:
	void havok_pair_search_contact_time(s_havok_contact_search_input *input, s_havok_timed_collision_pair *pair, s_havok_contact_search_output *output, float tolerance);

	// 0: a contact is within the tolerance (or the search was stopped);
	// 1: all contacts are clear; 2: there are none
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

// the smallest distance among the collected contacts (the largest float when
// there are none)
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

// Moves two bodies back and forth in time until their contacts are no closer than the tolerance.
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
					pair->result = -3;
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
			pair->result = -3;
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

// an array of 48-byte elements whose storage comes from the allocator's
// stack area (src/havok_contact_stack_storage.cpp)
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

// the narrow phase (src/havok_island_narrow_phase.cpp), seen here as the time search it
// also is: its pairs follow at +0x68
class c_havok_island_narrow_phase : public c_havok_contact_time_search
{
public:
	char unknown24[0x68 - 0x24];
	s_havok_timed_collision_pair *pairs;
	long pair_count;

	void havok_narrow_phase_search_pairs(void const *input);
};

// the narrow phase that searches for each pair's time of contact: a pair's
// result counts the steps it has advanced (negative once it has given up);
// its contacts are collected at that step's time, and the search moves on a
// step while one is too close, or back a step when every contact is clear of
// the earlier step's time too; the contacts then go to the agent's handler
// Capture callback arguments in retail order, and snapshot the pair count only
// after the temporary array has been allocated. Allocation may invoke a callback.
// the narrow phase that searches for each pair's time of contact: a pair's
// result counts the steps it has advanced (negative once it has given up);
// its contacts are collected at that step's time, and the search moves on a
// step while one is too close, or back a step when every contact is clear of
// the earlier step's time too; the contacts then go to the agent's handler
// @retail 0x317950
void c_havok_island_narrow_phase::havok_narrow_phase_search_pairs(void const *input)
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
		int const count = pair_count;
		s_havok_timed_collision_pair *pair = pairs;
		output.contacts = (s_havok_contact_sample_list *)&results;
		for (int index = count - 1; index >= 0; index--, pair++)
		{
			if (pair->collector != 0)
			{
				output.contacts->size = 0;
				long steps = pair->result;
				if (steps >= 0)
				{
					float step_time = steps * world->step_length + world->first_step_time;
					world->state->mode = 2;
					world->state->tolerance = step_time;
					{
						void *body_b = (char *)pair->second - 0x10;
						void *body_a = (char *)pair->first - 0x10;
						s_havok_contact_search_input *query = (s_havok_contact_search_input *)input;
						s_havok_contact_search_output *out = &output;
						pair->collector->collect(body_a, body_b, query, out);
					}
					if (classify(&output, step_time) != 0)
					{
						if (pair->result > 0)
						{
							long earlier = pair->result - 1;
							float earlier_time = earlier * world->step_length + world->first_step_time;
							if (havok_contacts_minimum_distance(&output) > earlier_time)
							{
								pair->result = earlier;
							}
						}
					}
					else
					{
						pair->result++;
						step_time += world->step_length;
						havok_pair_search_contact_time((s_havok_contact_search_input *)input, pair, &output, step_time);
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
					if (pair->result == -2 && classify(&output, 0.0f) != 0)
					{
						pair->result = 0;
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

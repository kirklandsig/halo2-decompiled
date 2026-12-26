// @flags /O2 /GL- /GX
// The island's narrow phase searches for a time when two bodies have contacts that meet the separation
// tolerance. havok_narrow_phase_search_pairs, at the end, goes through the island's pairs and adjusts the
// tolerance of each. For a pair with a contact below its tolerance, havok_pair_search_contact_time moves
// the bodies and samples their contacts at each trial time.
#include <math.h>
#include "havok_contact_stack_storage.h"
#include "contact_threshold_listener.h"
#include "havok_timer_marks.h"

#define k_havok_pair_member_offset 0x10

#define k_contact_search_fallback_tolerance -1000.0f

/* Both states bypass the time search. Only the second can return to step zero
   when the next sample has no penetration or rejection. */
enum e_contact_search_step
{
	_contact_search_step_failed = -3,
	_contact_search_step_retry = -2
};

enum e_contact_search_result
{
	_contact_search_result_below_tolerance = 0,
	_contact_search_result_acceptable = 1,
	_contact_search_result_no_contacts = 2
};

// Moves a body to a fraction of the current step. The second argument to move_to_time is the step length
// in seconds. The numbered methods occupy the positions before interpolate in c_motion_dispatch
// in havok_motion_base.h.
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

// A pair member starts at the broadphase link inside s_havok_pair_collidable in havok_pair_recorder.h.
// The collector takes the collision body 16 bytes before the link. The pointer to the body that owns
// the motion lies 16 bytes after the start of the link.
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

// The time search calls the contact collector on the agent in s_havok_island_agent_entry.
struct s_havok_timed_collision_pair
{
	s_havok_contact_pair_member *first;
	s_havok_contact_pair_member *second;
	c_havok_timed_contact_collector *agent;
	long search_step;
};

struct s_havok_contact_search_world
{
	char unknown00[0x244];
	float base_separation_tolerance;
	float tolerance_increment;
	float smallest_step;
	char unknown250[4];
	c_havok_contact_threshold_listener *contact_threshold_listener;
};

class c_havok_contact_time_search
{
public:
	void havok_pair_search_contact_time(s_havok_contact_search_input *input, s_havok_timed_collision_pair *pair, s_havok_contact_search_output *output, float tolerance);

	// Reports below tolerance if the listener rejected a contact or any distance is below tolerance,
	// otherwise acceptable if all contacts pass, or no contacts if the list is empty.
	__forceinline long classify(s_havok_contact_search_output const *output, float tolerance)
	{
		if (world->contact_threshold_listener->rejection_state == _contact_threshold_state_rejected)
		{
			return _contact_search_result_below_tolerance;
		}
		long result = _contact_search_result_no_contacts;
		for (long index = 0; index < output->contacts->size; index++)
		{
			if (output->contacts->data[index].distance < tolerance)
			{
				return _contact_search_result_below_tolerance;
			}
			result = _contact_search_result_acceptable;
		}
		return result;
	}

	char unknown00[0x20];
	s_havok_contact_search_world *world;
};

// Returns the smallest signed separation among the contacts.
// An empty list returns the largest finite float, so it clears the previous step's tolerance.
// @retail 0x3163c0
static float __cdecl havok_contacts_minimum_distance(s_havok_contact_search_output const *output)
{
	float smallest = k_real_max;
	for (long index = 0; index < output->contacts->size; index++)
	{
		if (output->contacts->data[index].distance < smallest)
		{
			smallest = output->contacts->data[index].distance;
		}
	}
	return smallest;
}

// Searches for a time when the pair has contacts within the separation tolerance.
// If one body is ahead of the other, the first trial has both at the earlier time. Without contacts there, the
// search moves only the later body through the interval between the two times. If a contact is already below
// tolerance at the earlier time, or the interval ends without contacts, the search moves both bodies together
// between the start of the step and the earlier time.
// Excessive penetration on the last trial makes the pair bypass later searches and use the fallback tolerance.
// A final miss leaves the bodies at their last trial poses.
// @retail 0x316460
void c_havok_contact_time_search::havok_pair_search_contact_time(s_havok_contact_search_input *input, s_havok_timed_collision_pair *pair, s_havok_contact_search_output *output, float tolerance)
{
	c_havok_contact_search_motion *first = pair->first->body->motion;
	c_havok_contact_search_motion *second = pair->second->body->motion;
	float const reached_a = first->time;
	float const reached_b = second->time;
	float const earliest = reached_a < reached_b ? reached_a : reached_b;
	// Rewind the further-advanced body to the earlier time and search its interval if separated.
	if (reached_a != reached_b)
	{
		c_havok_contact_search_motion *later = reached_a > reached_b ? first : second;
		later->move_to_time(earliest, input->step_length);
		output->contacts->size = 0;
		world->contact_threshold_listener->rejection_state = _contact_threshold_state_reset;
		world->contact_threshold_listener->threshold = tolerance;
		pair->agent->collect((char *)pair->first - k_havok_pair_member_offset,
			(char *)pair->second - k_havok_pair_member_offset, input, output);
		switch (classify(output, tolerance))
		{
		case _contact_search_result_acceptable:
			return;
		case _contact_search_result_no_contacts:
			{
				// Only the later body moves between these trials.
				float step = (float)fabs(reached_a - reached_b) * 0.5f;
				float time = earliest + step;
				while (step > world->smallest_step)
				{
					later->move_to_time(time, input->step_length);
					output->contacts->size = 0;
					world->contact_threshold_listener->rejection_state = _contact_threshold_state_reset;
					world->contact_threshold_listener->threshold = tolerance;
					pair->agent->collect((char *)pair->first - k_havok_pair_member_offset,
						(char *)pair->second - k_havok_pair_member_offset, input, output);
					switch (classify(output, tolerance))
					{
					case _contact_search_result_below_tolerance:
						step *= 0.5f;
						time -= step;
						break;
					case _contact_search_result_acceptable:
						return;
					case _contact_search_result_no_contacts:
						step *= 0.5f;
						time += step;
						break;
					}
				}
				// Excess penetration sends the later body back to the earlier time.
				if (classify(output, tolerance) == _contact_search_result_below_tolerance)
				{
					later->move_to_time(earliest, input->step_length);
					pair->search_step = _contact_search_step_failed;
					output->contacts->size = 0;
					world->contact_threshold_listener->rejection_state = _contact_threshold_state_reset;
					world->contact_threshold_listener->threshold = k_contact_search_fallback_tolerance;
					pair->agent->collect((char *)pair->first - k_havok_pair_member_offset,
						(char *)pair->second - k_havok_pair_member_offset, input, output);
					return;
				}
			}
			break;
		}
	}

	// Search from the start of the step to the earlier body's time, sampling both bodies together.
	// A sample below tolerance moves the next trial earlier. An empty sample without rejection moves it later.
	float time = (first->time < second->time ? first->time : second->time) * 0.5f;
	float step = time;
	while (step > world->smallest_step)
	{
		first->move_to_time(time, input->step_length);
		second->move_to_time(time, input->step_length);
		world->contact_threshold_listener->rejection_state = _contact_threshold_state_reset;
		world->contact_threshold_listener->threshold = tolerance;
		output->contacts->size = 0;
		pair->agent->collect((char *)pair->first - k_havok_pair_member_offset,
			(char *)pair->second - k_havok_pair_member_offset, input, output);
		switch (classify(output, tolerance))
		{
		case _contact_search_result_below_tolerance:
			step *= 0.5f;
			time -= step;
			break;
		case _contact_search_result_acceptable:
			return;
		case _contact_search_result_no_contacts:
			step *= 0.5f;
			time = step + time;
			break;
		}
	}
	if (step <= world->smallest_step)
	{
		// The fallback returns both bodies to their original times.
		if (classify(output, tolerance) == _contact_search_result_below_tolerance)
		{
			pair->search_step = _contact_search_step_failed;
			first->move_to_time(reached_a, input->step_length);
			second->move_to_time(reached_b, input->step_length);
			world->contact_threshold_listener->threshold = k_contact_search_fallback_tolerance;
			output->contacts->size = 0;
			pair->agent->collect((char *)pair->first - k_havok_pair_member_offset,
				(char *)pair->second - k_havok_pair_member_offset, input, output);
		}
	}
}

// This view of c_havok_island_collision_detection in havok_island_step.h has the time search as its base to match
// the original's code.
#define c_havok_island_contact_search_view c_havok_island_collision_detection
class c_havok_island_contact_search_view : public c_havok_contact_time_search
{
public:
	char unknown24[0x68 - 0x24];
	s_havok_timed_collision_pair *pairs;
	long pair_count;

	void havok_narrow_phase_search_pairs(void const *input);
};
CHECK_OFFSET(c_havok_island_contact_search_view, pairs, 0x68);
#undef c_havok_island_contact_search_view

// Collects contacts for each active pair in the island and searches for a contact time when needed.
// For a nonnegative search_step, the tolerance is the world's base tolerance plus that many increments.
// A rejected contact or a separation below tolerance raises the step by one before the search. Otherwise
// a positive step drops by one if the smallest separation exceeds the tolerance of the step below.
// Negative steps bypass the search and use the fallback threshold. A pair marked for retry returns to
// step zero if no contact is rejected and none has a negative separation.
// The handler receives the last sample, even when it is empty.
// @retail 0x317950
void c_havok_island_collision_detection::havok_narrow_phase_search_pairs(void const *input)
{
	// Record the start of narrow phase timing if the timing buffer has room.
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
		s_havok_stack_contact_array results(k_initial_contact_buffer_capacity);
		// The count and pair list are read after allocation to match the original's code.
		int const count = pair_count;
		s_havok_timed_collision_pair *pair = pairs;
		output.contacts = (s_havok_contact_sample_list *)&results;
		// Test each active pair, running a contact time search when contacts fall below tolerance.
		for (int index = count - 1; index >= 0; index--, pair++)
		{
			if (pair->agent != 0)
			{
				output.contacts->size = 0;
				long tolerance_step = pair->search_step;
				if (tolerance_step >= 0)
				{
					float separation_tolerance = tolerance_step * world->tolerance_increment + world->base_separation_tolerance;
					world->contact_threshold_listener->rejection_state = _contact_threshold_state_reset;
					world->contact_threshold_listener->threshold = separation_tolerance;
					{
						// The second body is read first to match the original's code.
						void *body_b = (char *)pair->second - k_havok_pair_member_offset;
						void *body_a = (char *)pair->first - k_havok_pair_member_offset;
						s_havok_contact_search_input *query = (s_havok_contact_search_input *)input;
						s_havok_contact_search_output *out = &output;
						pair->agent->collect(body_a, body_b, query, out);
					}
					if (classify(&output, separation_tolerance) != _contact_search_result_below_tolerance)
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
					// Negative steps collect one sample at the fallback threshold.
					world->contact_threshold_listener->rejection_state = _contact_threshold_state_reset;
					world->contact_threshold_listener->threshold = k_contact_search_fallback_tolerance;
					{
						void *body_b = (char *)pair->second - k_havok_pair_member_offset;
						void *body_a = (char *)pair->first - k_havok_pair_member_offset;
						s_havok_contact_search_input *query = (s_havok_contact_search_input *)input;
						s_havok_contact_search_output *out = &output;
						pair->agent->collect(body_a, body_b, query, out);
					}
					// A pair marked for retry returns to the base tolerance once the zero tolerance test passes.
					if (pair->search_step == _contact_search_step_retry && classify(&output, 0.0f) != _contact_search_result_below_tolerance)
					{
						pair->search_step = 0;
					}
				}
				// Deliver the final collected contacts to the pair's contact handler.
				{
					c_havok_pair_contact_receiver *handler = pair->agent->handler;
					void *body_b = (char *)pair->second - k_havok_pair_member_offset;
					void *body_a = (char *)pair->first - k_havok_pair_member_offset;
					s_havok_contact_search_input *query = (s_havok_contact_search_input *)input;
					s_havok_contact_search_output *out = &output;
					handler->handle(body_a, body_b, query, out);
				}
			}
		}
	}
	havok_timer_try_append("Et");
}

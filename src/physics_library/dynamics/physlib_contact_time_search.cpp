// @flags /O2 /GL- /GX
// The narrow phase tests bodies whose bounds overlap. It searches for a time when they have contacts
// and none of these is below the separation tolerance. The tolerance is a signed distance in world units.
// The game sets it below zero (penetration_limit in physlib_world.h), so it says how deep two bodies may overlap.
// The increment is negative too, so each further step allows a deeper overlap.
// An island is a group of bodies that the world steps together.
// physlib_narrow_phase_search_pairs, at the end, goes through the island's pairs and adjusts the
// tolerance of each. For a rejected contact or one below tolerance, physlib_pair_search_contact_time moves
// the bodies and samples their contacts at each trial time.
#include <math.h>
#include "physlib_contact_stack_storage.h"
#include "contact_threshold_listener.h"
#include "physlib_timer_marks.h"
#include "physlib_pair_recorder.h"
#include "physlib_world.h"
#include "layout_checks.h"

/* A sample at this tolerance accepts nearly everything. It rejects only an overlap deeper than 1000 world units. */
#define k_contact_search_fallback_tolerance -1000.0f

/* Special values of a pair's search_step. From zero up, search_step counts the increments added to the
   base tolerance. Every negative value bypasses the time search, also the -1 that other files store for a pair
   without a search. A search that ends below tolerance stores the failed state. Of the negative states,
   only retry can return to step zero, when the next sample has no penetration or rejection.
   No code in src/ sets the retry state. */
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
// in seconds. Only move_to_time is called here. It occupies the interpolate slot
// of c_motion_dispatch in physlib_motion_base.h.
class c_physlib_contact_search_motion
{
public:
	virtual void destructor_slot() {}
	virtual void integrate_slot() {}
	virtual void apply_accumulated_slot() {}
	virtual void write_state_slot() {}
	virtual void read_state_slot() {}
	virtual void output_size_slot() {}
	virtual void kind_slot() {}
	virtual void set_mass_slot() {}
	virtual void physlib_motion_set_inverse_mass_slot() {}
	virtual void inertia_slot() {}
	virtual void inertia_in_world_space_slot() {}
	virtual void set_inertia_slot() {}
	virtual void set_inverse_inertia_slot() {}
	virtual void inverse_inertia_local_slot() {}
	virtual void inverse_inertia_world_slot() {}
	virtual void set_local_centre_slot() {}
	virtual void store_position_slot() {}
	virtual void set_rotation_slot() {}
	virtual void set_position_rotation_slot() {}
	virtual void store_transform_slot() {}
	virtual void store_linear_velocity_slot() {}
	virtual void store_angular_velocity_slot() {}
	virtual void velocity_at_slot() {}
	virtual void apply_impulse_slot() {}
	virtual void apply_impulse_at_slot() {}
	virtual void apply_spin_impulse_slot() {}
	virtual void add_force_at_slot() {}
	virtual void add_force_slot() {}
	virtual void add_torque_slot() {}
	virtual void move_to_time(float trial_fraction, float step_length) {}

	char unknown04[0x78];
	float sweep_fraction;
};

struct s_physlib_contact_search_body
{
	char unknown00[0x3c];
	c_physlib_contact_search_motion *motion;
};

// A pair points to the broad phase link just after s_physlib_pair_collidable::body.
// Subtracting the header size recovers the enclosing record without a base class null check.
// Its owner supplies the motion, while the agent and contact manager take the collision body.
#define PHYSLIB_CONTACT_COLLIDABLE(link) \
	((s_physlib_pair_collidable *)((char *)(link) - (long)sizeof(s_physlib_collidable_shape_header)))

struct s_physlib_contact_search_input
{
	s_physlib_collision_input_fields collision_input;
	float step_length;
};

struct s_physlib_contact_distance_sample
{
	float position[3];
	float distance; // Signed separation in the fourth lane of the world point.
	char normal_and_contact_id[0x20]; // Includes the trailing padding of s_physlib_agent_contact_point.
};

CHECK_SIZE(s_physlib_contact_distance_sample, k_physlib_contact_buffer_entry_size);

struct s_physlib_contact_sample_list
{
	s_physlib_contact_distance_sample *data;
	long size;
};

struct s_physlib_contact_search_output
{
	s_physlib_contact_sample_list *contacts;
};

// The contact manager handles the final sample after the agent collects it.
class c_physlib_pair_contact_receiver
{
public:
	virtual void destructor_slot() {}
	virtual void add_slot() {}
	virtual void remove_slot() {}
	virtual void handle(void *first, void *second, s_physlib_contact_search_input *input, s_physlib_contact_search_output *output) {}
};

// The collision agent tests one pair of bodies and collects its contacts.
class c_physlib_timed_contact_collector
{
public:
	virtual void destructor_slot() {}
	virtual void penetration_query_slot() {}
	virtual void closest_points_query_slot() {}
	virtual void linear_cast_slot() {}
	virtual void collect(void *first, void *second, s_physlib_contact_search_input *input, s_physlib_contact_search_output *output) {}

	long size_flags_and_reference_count; // Low half holds the allocation size and flags.
	c_physlib_pair_contact_receiver *handler;
};

// One pair of bodies in the island, a view of s_physlib_island_agent_entry. The time search calls the contact
// collector on its agent. With an agent, search_step counts tolerance increments or holds a negative value.
// The negative values are -1 and the states in e_contact_search_step. Without an agent, search_step can be unset.
struct s_physlib_timed_collision_pair
{
	s_physlib_broadphase_pair_link *first;
	s_physlib_broadphase_pair_link *second;
	c_physlib_timed_contact_collector *agent;
	long search_step;
};

// This view reads the minimum time fraction as a float and the listener as a pointer.
// c_physlib_world stores both as words.
struct s_physlib_contact_search_world
{
	char before_tolerances[offsetof(c_physlib_world, penetration_limit)];
	float base_separation_tolerance;
	float tolerance_increment;
	float minimum_step_fraction;
	c_physlib_immovable_body_filter *pair_filter;
	c_physlib_contact_threshold_listener *contact_threshold_listener;
};

class c_physlib_contact_time_search
{
public:
	void physlib_pair_search_contact_time(s_physlib_contact_search_input *input, s_physlib_timed_collision_pair *pair, s_physlib_contact_search_output *output, float tolerance);

	// Reports below tolerance if the listener rejected a contact or any distance is below tolerance,
	// otherwise acceptable if all contacts pass, or no contacts if the list is empty.
	__forceinline long classify(s_physlib_contact_search_output const *output, float tolerance)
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
	s_physlib_contact_search_world *world;
};

// Returns the smallest signed separation among the contacts.
// An empty list returns the largest finite float, which exceeds the tolerance of the search step below.
// @retail 0x3163c0
static float __cdecl physlib_contacts_minimum_distance(s_physlib_contact_search_output const *output)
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

// Searches for a time when the pair has contacts and none of them is below the separation tolerance.
// If one body is ahead of the other, the first trial has both at the earlier time. Without contacts there, the
// search moves only the later body through the interval between the two times. If a contact is already below
// tolerance at the earlier time, or the interval ends without contacts, the search moves both bodies together
// between the start of the step and the earlier time.
// A listener rejection counts as a sample below tolerance. If the last trial falls below tolerance,
// the pair bypasses later searches and collects another sample at the fallback tolerance.
// For that fallback sample, a search of just the later body returns it to the earlier time.
// A search of both bodies returns each to its original time. An acceptable trial keeps its poses.
// An empty final sample without rejection leaves the bodies at their last trial poses.
// @retail 0x316460
void c_physlib_contact_time_search::physlib_pair_search_contact_time(s_physlib_contact_search_input *input, s_physlib_timed_collision_pair *pair, s_physlib_contact_search_output *output, float tolerance)
{
	c_physlib_contact_search_motion *first = ((s_physlib_contact_search_body *)PHYSLIB_CONTACT_COLLIDABLE(pair->first)->owner)->motion;
	c_physlib_contact_search_motion *second = ((s_physlib_contact_search_body *)PHYSLIB_CONTACT_COLLIDABLE(pair->second)->owner)->motion;
	float const reached_a = first->sweep_fraction;
	float const reached_b = second->sweep_fraction;
	float const earliest = reached_a < reached_b ? reached_a : reached_b;
	// Rewind the further-advanced body to the earlier time and search its interval if separated.
	if (reached_a != reached_b)
	{
		c_physlib_contact_search_motion *later = reached_a > reached_b ? first : second;
		later->move_to_time(earliest, input->step_length);
		output->contacts->size = 0;
		world->contact_threshold_listener->rejection_state = _contact_threshold_state_reset;
		world->contact_threshold_listener->threshold = tolerance;
		pair->agent->collect(&PHYSLIB_CONTACT_COLLIDABLE(pair->first)->body,
			&PHYSLIB_CONTACT_COLLIDABLE(pair->second)->body, input, output);
		switch (classify(output, tolerance))
		{
		case _contact_search_result_acceptable:
			return;
		case _contact_search_result_no_contacts:
			{
				// Only the later body moves between these trials.
				float half_interval_fraction = (float)fabs(reached_a - reached_b) * 0.5f;
				float trial_fraction = earliest + half_interval_fraction;
				while (half_interval_fraction > world->minimum_step_fraction)
				{
					later->move_to_time(trial_fraction, input->step_length);
					output->contacts->size = 0;
					world->contact_threshold_listener->rejection_state = _contact_threshold_state_reset;
					world->contact_threshold_listener->threshold = tolerance;
					pair->agent->collect(&PHYSLIB_CONTACT_COLLIDABLE(pair->first)->body,
						&PHYSLIB_CONTACT_COLLIDABLE(pair->second)->body, input, output);
					switch (classify(output, tolerance))
					{
					case _contact_search_result_below_tolerance:
						half_interval_fraction *= 0.5f;
						trial_fraction -= half_interval_fraction;
						break;
					case _contact_search_result_acceptable:
						return;
					case _contact_search_result_no_contacts:
						half_interval_fraction *= 0.5f;
						trial_fraction += half_interval_fraction;
						break;
					}
				}
				// A sample below tolerance sends the later body back to the earlier time.
				if (classify(output, tolerance) == _contact_search_result_below_tolerance)
				{
					later->move_to_time(earliest, input->step_length);
					pair->search_step = _contact_search_step_failed;
					output->contacts->size = 0;
					world->contact_threshold_listener->rejection_state = _contact_threshold_state_reset;
					world->contact_threshold_listener->threshold = k_contact_search_fallback_tolerance;
					pair->agent->collect(&PHYSLIB_CONTACT_COLLIDABLE(pair->first)->body,
						&PHYSLIB_CONTACT_COLLIDABLE(pair->second)->body, input, output);
					return;
				}
			}
			break;
		}
	}

	// Search from the start of the step to the earlier body's time, sampling both bodies together.
	// A sample below tolerance moves the next trial earlier. An empty sample without rejection moves it later.
	float trial_fraction = (first->sweep_fraction < second->sweep_fraction ?
		first->sweep_fraction : second->sweep_fraction) * 0.5f;
	float half_interval_fraction = trial_fraction;
	while (half_interval_fraction > world->minimum_step_fraction)
	{
		first->move_to_time(trial_fraction, input->step_length);
		second->move_to_time(trial_fraction, input->step_length);
		world->contact_threshold_listener->rejection_state = _contact_threshold_state_reset;
		world->contact_threshold_listener->threshold = tolerance;
		output->contacts->size = 0;
		pair->agent->collect(&PHYSLIB_CONTACT_COLLIDABLE(pair->first)->body,
			&PHYSLIB_CONTACT_COLLIDABLE(pair->second)->body, input, output);
		switch (classify(output, tolerance))
		{
		case _contact_search_result_below_tolerance:
			half_interval_fraction *= 0.5f;
			trial_fraction -= half_interval_fraction;
			break;
		case _contact_search_result_acceptable:
			return;
		case _contact_search_result_no_contacts:
			half_interval_fraction *= 0.5f;
			trial_fraction = half_interval_fraction + trial_fraction;
			break;
		}
	}
	if (half_interval_fraction <= world->minimum_step_fraction)
	{
		// If the search that moves both bodies fails, restore each body's own original time.
		if (classify(output, tolerance) == _contact_search_result_below_tolerance)
		{
			pair->search_step = _contact_search_step_failed;
			first->move_to_time(reached_a, input->step_length);
			second->move_to_time(reached_b, input->step_length);
			world->contact_threshold_listener->threshold = k_contact_search_fallback_tolerance;
			output->contacts->size = 0;
			pair->agent->collect(&PHYSLIB_CONTACT_COLLIDABLE(pair->first)->body,
				&PHYSLIB_CONTACT_COLLIDABLE(pair->second)->body, input, output);
		}
	}
}

// This view of c_physlib_island_collision_detection in physlib_island_step.h has the time search as its base to match
// the original's code.
#define c_physlib_island_contact_search_view c_physlib_island_collision_detection
class c_physlib_island_contact_search_view : public c_physlib_contact_time_search
{
public:
	char unknown24[0x68 - 0x24];
	s_physlib_timed_collision_pair *pairs;
	long pair_count;

	void physlib_narrow_phase_search_pairs(void const *input);
};
CHECK_OFFSET(c_physlib_island_contact_search_view, pairs, 0x68);
#undef c_physlib_island_contact_search_view

// Collects contacts for each active pair in the island and searches for a contact time when needed.
// For a nonnegative search_step, the tolerance is the world's base tolerance plus that many increments.
// A rejected contact or a separation below tolerance raises the step by one before the search. Otherwise
// a positive step drops by one if the smallest separation exceeds the tolerance of the step below.
// Negative steps bypass the search and use the fallback threshold. A pair marked for retry returns to
// step zero if no contact is rejected and none has a negative separation.
// The handler receives the last sample, even when it is empty.
// @retail 0x317950
void c_physlib_island_collision_detection::physlib_narrow_phase_search_pairs(void const *input)
{
	// Record the start of narrow phase timing if the timing buffer has room.
	// physlib_timer_marks.h explains the letters at the start of a label.
	s_physlib_timer_mark *mark = (s_physlib_timer_mark *)g_physlib_timing_buffer_cursor;
	bool const room = (char *)mark < g_physlib_timing_buffer_limit;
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
		g_physlib_timing_buffer_cursor = (char *)(mark + 1);
	}
	{
		s_physlib_contact_search_output output;
		s_physlib_stack_contact_array results(k_initial_contact_buffer_capacity);
		// The count and pair list are read after allocation to match the original's code.
		int const count = pair_count;
		s_physlib_timed_collision_pair *pair = pairs;
		// The stack array starts with the contact data pointer and its live count.
		output.contacts = (s_physlib_contact_sample_list *)&results;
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
						void *body_b = &PHYSLIB_CONTACT_COLLIDABLE(pair->second)->body;
						void *body_a = &PHYSLIB_CONTACT_COLLIDABLE(pair->first)->body;
						s_physlib_contact_search_input *query = (s_physlib_contact_search_input *)input;
						s_physlib_contact_search_output *out = &output;
						pair->agent->collect(body_a, body_b, query, out);
					}
					if (classify(&output, separation_tolerance) != _contact_search_result_below_tolerance)
					{
						if (pair->search_step > 0)
						{
							long earlier = pair->search_step - 1;
							float previous_tolerance = earlier * world->tolerance_increment + world->base_separation_tolerance;
							if (physlib_contacts_minimum_distance(&output) > previous_tolerance)
							{
								pair->search_step = earlier;
							}
						}
					}
					else
					{
						pair->search_step++;
						separation_tolerance += world->tolerance_increment;
						physlib_pair_search_contact_time((s_physlib_contact_search_input *)input, pair, &output, separation_tolerance);
					}
				}
				else
				{
					// Negative steps collect one sample at the fallback threshold. It rejects only an overlap
					// deeper than 1000 world units.
					world->contact_threshold_listener->rejection_state = _contact_threshold_state_reset;
					world->contact_threshold_listener->threshold = k_contact_search_fallback_tolerance;
					{
						void *body_b = &PHYSLIB_CONTACT_COLLIDABLE(pair->second)->body;
						void *body_a = &PHYSLIB_CONTACT_COLLIDABLE(pair->first)->body;
						s_physlib_contact_search_input *query = (s_physlib_contact_search_input *)input;
						s_physlib_contact_search_output *out = &output;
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
					c_physlib_pair_contact_receiver *handler = pair->agent->handler;
					void *body_b = &PHYSLIB_CONTACT_COLLIDABLE(pair->second)->body;
					void *body_a = &PHYSLIB_CONTACT_COLLIDABLE(pair->first)->body;
					s_physlib_contact_search_input *query = (s_physlib_contact_search_input *)input;
					s_physlib_contact_search_output *out = &output;
					handler->handle(body_a, body_b, query, out);
				}
			}
		}
	}
	physlib_timer_try_append("Et");
}

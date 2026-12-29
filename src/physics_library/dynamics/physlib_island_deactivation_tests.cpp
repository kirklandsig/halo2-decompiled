// @flags /O2 /GL-
// An island is a group of bodies simulated together. While it sleeps, the world skips its motion updates.
// Each body's deactivator decides whether that body is still enough to sleep.
// Strict and relaxed timers poll the island's entities to decide when the island can sleep. Every
// entity must have a deactivator and vote in favor. If both tests are due, only the strict timer consumes a period.
#include "physlib_island_step.h"

enum
{
	k_physlib_strict_sleep_prior_rounds = 5
};

class c_physlib_entity_deactivation_tests
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual s_physlib_deactivation_vote strict_sleep_test(s_physlib_deactivation_entity *entry) { return s_physlib_deactivation_vote(); }
	virtual s_physlib_deactivation_vote relaxed_sleep_test(s_physlib_deactivation_entity *entry) { return s_physlib_deactivation_vote(); }
};

struct s_physlib_deactivation_entity
{
	char unknown0[0x54];
	c_physlib_entity_deactivation_tests *deactivator;
};

// The part of the world that holds the timer threshold for each kind of sleep test, in seconds.
// Other code copies these periods and clears the island's timers as integer words. Here both are floats.
struct s_physlib_deactivation_periods
{
	char unknown0[0x30];
	float strict_sleep_test_time;
	float relaxed_sleep_test_time;
};

// Advance both timers and return true if the island can sleep on this step.
// Starting at zero, the strict test counts five unanimous votes and allows sleep on the sixth.
// A failed vote leaves the count intact. The relaxed test needs only one unanimous vote.
// @retail 0x316b30
s_physlib_deactivation_vote c_physlib_island_deactivation_timers::physlib_island_can_deactivate(float const *step_seconds)
{
	strict_elapsed_seconds += *step_seconds;
	float const relaxed_timer = relaxed_elapsed_seconds + *step_seconds;
	relaxed_elapsed_seconds = relaxed_timer;
	s_physlib_deactivation_periods const *world_periods = world;
	bool const strict_check_due = strict_elapsed_seconds > world_periods->strict_sleep_test_time;
	bool const relaxed_check_due = relaxed_timer > world_periods->relaxed_sleep_test_time;

	// Poll every deactivator even after a failed vote so each can update its reference pose.
	if (strict_check_due)
	{
		strict_elapsed_seconds -= world_periods->strict_sleep_test_time;
		bool all_can_sleep = true;
		for (long i = 0; i < body_count; i++)
		{
			if (!bodies[i]->deactivator || !bodies[i]->deactivator->strict_sleep_test(bodies[i]).value)
			{
				all_can_sleep = false;
			}
		}
		if (!all_can_sleep)
		{
			return false;
		}
		if (successful_strict_check_count < k_physlib_strict_sleep_prior_rounds)
		{
			successful_strict_check_count++;
			return false;
		}
		successful_strict_check_count = 0;
		return true;
	}
	if (relaxed_check_due)
	{
		relaxed_elapsed_seconds = relaxed_timer - world_periods->relaxed_sleep_test_time;
		bool all_can_sleep = true;
		for (long i = 0; i < body_count; i++)
		{
			if (!bodies[i]->deactivator || !bodies[i]->deactivator->relaxed_sleep_test(bodies[i]).value)
			{
				all_can_sleep = false;
			}
		}
		if (all_can_sleep)
		{
			return true;
		}
	}
	return false;
}

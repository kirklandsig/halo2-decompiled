// @flags /O2 /GL-
// Strict and relaxed timers poll the island's entities to decide when the island can sleep. Every
// entity must have a deactivator and vote in favor. If both tests are due, only the strict timer consumes a period.

enum
{
	k_havok_strict_sleep_prior_rounds = 5
};

struct s_havok_deactivation_vote
{
	char value;

	s_havok_deactivation_vote() {}
	s_havok_deactivation_vote(bool value_) : value((char)value_) {}
};

struct s_havok_deactivation_entity;

class c_havok_entity_deactivation_tests
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual s_havok_deactivation_vote strict_sleep_test(s_havok_deactivation_entity *entry) { return s_havok_deactivation_vote(); }
	virtual s_havok_deactivation_vote relaxed_sleep_test(s_havok_deactivation_entity *entry) { return s_havok_deactivation_vote(); }
};

struct s_havok_deactivation_entity
{
	char unknown0[0x54];
	c_havok_entity_deactivation_tests *deactivator;
};

// The world copies the periods and the island clears the timers as words. Both count float seconds here.
struct s_havok_deactivation_periods
{
	char unknown0[0x30];
	float strict_sleep_check_time;
	float relaxed_sleep_check_time;
};

class c_havok_island_deactivation_timers
{
public:
	char unknown0[0x20];
	s_havok_deactivation_periods const *settings;
	char unknown24[8];
	char successful_check_count;
	char unknown2d[7];
	float short_deactivation_time;
	float long_deactivation_time;
	s_havok_deactivation_entity **entries;
	long count;

	s_havok_deactivation_vote havok_island_can_deactivate(float const *step_seconds);
};

// Starting at zero, the strict timer counts five unanimous votes and allows sleep on the sixth. A
// failed vote leaves the count intact. The relaxed timer needs only one unanimous vote.
// @retail 0x316b30
s_havok_deactivation_vote c_havok_island_deactivation_timers::havok_island_can_deactivate(float const *step_seconds)
{
	short_deactivation_time += *step_seconds;
	float const relaxed_timer = long_deactivation_time + *step_seconds;
	long_deactivation_time = relaxed_timer;
	s_havok_deactivation_periods const *world_periods = settings;
	bool const strict_check_due = short_deactivation_time > world_periods->strict_sleep_check_time;
	bool const relaxed_check_due = relaxed_timer > world_periods->relaxed_sleep_check_time;

	// Poll every deactivator even after a failed vote so each can update its reference pose.
	if (strict_check_due)
	{
		short_deactivation_time -= world_periods->strict_sleep_check_time;
		bool all_can_sleep = true;
		for (long i = 0; i < count; i++)
		{
			if (!entries[i]->deactivator || !entries[i]->deactivator->strict_sleep_test(entries[i]).value)
			{
				all_can_sleep = false;
			}
		}
		if (!all_can_sleep)
		{
			return false;
		}
		if (successful_check_count < k_havok_strict_sleep_prior_rounds)
		{
			successful_check_count++;
			return false;
		}
		successful_check_count = 0;
		return true;
	}
	if (relaxed_check_due)
	{
		long_deactivation_time = relaxed_timer - world_periods->relaxed_sleep_check_time;
		bool all_can_sleep = true;
		for (long i = 0; i < count; i++)
		{
			if (!entries[i]->deactivator || !entries[i]->deactivator->relaxed_sleep_test(entries[i]).value)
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

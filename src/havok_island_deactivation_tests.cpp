// @flags /O2 /GL-
// Strict and relaxed timers poll the island's entities to decide when the island can sleep. Every
// entity must have a deactivator and vote in favor. Timer A runs the strict test and timer B
// runs the relaxed test. If both are due, only A consumes a period.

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
	virtual s_havok_deactivation_vote slot_5(s_havok_deactivation_entity *entry) { return s_havok_deactivation_vote(); }
	virtual s_havok_deactivation_vote slot_6(s_havok_deactivation_entity *entry) { return s_havok_deactivation_vote(); }
};

struct s_havok_deactivation_entity
{
	char unknown0[0x54];
	c_havok_entity_deactivation_tests *deactivator;
};

struct s_havok_deactivation_periods
{
	char unknown0[0x30];
	float period_a;
	float period_b;
};

class c_havok_island_deactivation_timers
{
public:
	char unknown0[0x20];
	s_havok_deactivation_periods const *settings;
	char unknown24[8];
	char rounds;
	char unknown2d[7];
	float timer_a;
	float timer_b;
	s_havok_deactivation_entity **entries;
	long count;

	s_havok_deactivation_vote havok_island_can_deactivate(float const *step_seconds);
};

// Starting at zero, the strict timer counts five unanimous votes and allows sleep on the sixth. A
// failed vote leaves the count intact. The relaxed timer needs only one unanimous vote.
// @retail 0x316b30
s_havok_deactivation_vote c_havok_island_deactivation_timers::havok_island_can_deactivate(float const *step_seconds)
{
	timer_a += *step_seconds;
	float const relaxed_timer = timer_b + *step_seconds;
	timer_b = relaxed_timer;
	s_havok_deactivation_periods const *world_periods = settings;
	bool const strict_check_due = timer_a > world_periods->period_a;
	bool const relaxed_check_due = relaxed_timer > world_periods->period_b;

	// Poll every deactivator even after a failed vote so each can update its reference pose.
	if (strict_check_due)
	{
		timer_a -= world_periods->period_a;
		bool all_can_sleep = true;
		for (long i = 0; i < count; i++)
		{
			if (!entries[i]->deactivator || !entries[i]->deactivator->slot_5(entries[i]).value)
			{
				all_can_sleep = false;
			}
		}
		if (!all_can_sleep)
		{
			return false;
		}
		if (rounds < k_havok_strict_sleep_prior_rounds)
		{
			rounds++;
			return false;
		}
		rounds = 0;
		return true;
	}
	if (relaxed_check_due)
	{
		timer_b = relaxed_timer - world_periods->period_b;
		bool all_can_sleep = true;
		for (long i = 0; i < count; i++)
		{
			if (!entries[i]->deactivator || !entries[i]->deactivator->slot_6(entries[i]).value)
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

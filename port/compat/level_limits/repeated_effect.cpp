// Tests that a repeating effect such as smoke or sparks uses the expected random numbers
// to choose its next event. Each event has a chance to be skipped. If a level makes every
// event impossible to play, the effect must end.

#include "../../../src/effects/effect_instances.cpp"
#include "../network_limits/limits.h"

enum { EVENTS = 3 };

s_tag_instance *g_tag_instances;
s_random_globals *g_random_seeds;

static s_tag_instance tags[1];
static s_random_globals seeds;
static s_effect_definition definition;
static s_effect_event events[EVENTS];

/* Returns the index of the next event when the effect starts over.
   If the game reaches its limit on skipped events, it returns EVENTS to end the effect. */
static long follows(real first, real second, real third, dword seed)
{
	s_effect_datum effect;

	memset(&effect, 0, sizeof(effect));
	effect.is_sustained = true;
	effect.event_index = EVENTS - 1;
	events[0].skip_chance = first;
	events[1].skip_chance = second;
	events[2].skip_chance = third;
	seeds.local_seed = port_seed = seed;
	return effect_choose_next_event(&effect);
}

static void port_test(void)
{
	bool same = true, chose_third_event = false;

	limit_seconds(3);
	definition.restart_event_index = NONE;
	definition.event_count = EVENTS;
	definition.events = events;
	tags[0].bytes = (byte *)&definition;
	g_tag_instances = tags;
	g_random_seeds = &seeds;

	limit_check(follows(0.0f, 1.0f, 1.0f, 1) == 0 && seeds.local_seed == 1,
		"an event that is never skipped comes without a random number");
	limit_check(follows(2.0f, 0.0f, 2.0f, 1) == 1, "one that is always skipped is passed over");
	for (dword seed = 1; seed < 200; seed++)
	{
		static real const chances[EVENTS] = { 0.9f, 0.5f, 0.9f };
		long found = follows(chances[0], chances[1], chances[2], seed);
		long wanted = 0;

		while (port_draw() < chances[wanted])
			wanted = (wanted + 1) % EVENTS;
		same = same && found == wanted && seeds.local_seed == port_seed;
		chose_third_event = chose_third_event || found == 2;
	}
	limit_check(same && chose_third_event, "the others play by the same random numbers");
	limit_check(follows(1.5f, 2.0f, 1.5f, 1) == EVENTS, "the effect ends where none of its events can play");
}

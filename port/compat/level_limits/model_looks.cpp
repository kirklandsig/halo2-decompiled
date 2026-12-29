// Tests how the game chooses a look for a part of a model when it creates an object.
// The part can be the helmet that a character wears.
// For a visible part without variant choices, the random draw uses the first 32 looks that allow a random choice.
// A single choice needs no draw.

#include "../../../src/objects/render_model_nodes_and_permutations.cpp"
#include "../network_limits/limits.h"

enum { ROOM = k_permutation_choice_limit, FIRST_ELIGIBLE = 3, FAR_MORE = 2000, SEED_LIMIT = 400, SPREAD = 1000003 };

s_tag_instance *g_tag_instances;
s_random_globals *g_random_seeds;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }

static s_tag_instance tags[1];
static s_random_globals seeds;
static s_model_tag_view model;
static s_model_region_mapping part;

/* Returns the index of the chosen look. The first not_random entries stay out of the random draw.
   If that leaves no eligible look, the game takes the first entry. */
static long chosen(long looks, long not_random, dword seed)
{
	char look = 0;
	s_region_permutation_choice choice;

	part.permutation_count = looks;
	for (long i = 0; i < looks; i++)
		part.permutations[i].flags = i < not_random ? k_permutation_is_not_random_flag : 0;
	seeds.deterministic_seed = port_seed = seed;
	render_model_choose_permutations(0, NONE, &look, &choice, 0);
	return look;
}

static void port_test(void)
{
	bool draws_match = true, chose_last = false;

	part.permutations = (s_model_permutation_mapping *)memory_before_a_wall(FAR_MORE * sizeof(s_model_permutation_mapping));
	model.region_count = 1;
	model.region_mappings = &part;
	tags[0].bytes = (byte *)&model;
	g_tag_instances = tags;
	g_random_seeds = &seeds;

	limit_check(chosen(5, 4, 1) == 4 && chosen(5, 5, 1) == 0, "the only look, or the first one, is taken without a choice");
	for (dword i = 1; i < SEED_LIMIT; i++)
	{
		long look = chosen(FIRST_ELIGIBLE + ROOM, FIRST_ELIGIBLE, i * SPREAD);
		real draw = port_draw() * ROOM;
		long wanted = FIRST_ELIGIBLE;

		while (wanted - FIRST_ELIGIBLE + 1 < draw)
			wanted++;
		draws_match = draws_match && look == wanted && seeds.deterministic_seed == port_seed;
		chose_last = chose_last || look == FIRST_ELIGIBLE + ROOM - 1;
	}
	/* Check each choice and its seed against the draw. Only the last eligible look must occur. */
	limit_check(draws_match && chose_last, "each of 32 is chosen by the random number");
	limit_check(told == 0, "nothing is said");

	bool within_limit = true;
	for (dword i = 1; i < SEED_LIMIT; i++)
	{
		long look = chosen(ROOM + 1, 0, i * SPREAD);
		within_limit = within_limit && look >= 0 && look < ROOM;
	}
	limit_check(within_limit, "the 33rd is never chosen");
	limit_check(told > 0, "the limit is told");
	long look = chosen(FAR_MORE, 0, 1);
	limit_check(look >= 0 && look < ROOM, "nor is one of many more");
}

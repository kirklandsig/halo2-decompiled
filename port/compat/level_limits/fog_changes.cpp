// Tests what the game does with more changes of fog than it has room for. A level can turn a fog into others over time.
// A fog has two others at most, and the rest are left out. At most 24 places around the viewer can have a fog that
// changes, and the others keep theirs.

#include "../../../src/rendering/fog_ramp_blending.cpp"
#include "../network_limits/limits.h"

enum { PLACES = 40, ROOM = k_ramped_fog_entry_limit, FOGS = 5, LINKS = 200, LAYER_SPACING = 16 };

s_loaded_scenario *g_scenario;
s_structure_bsp_tag *g_loaded_level_section;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }

static real amounts[LINKS];
real interpolator_evaluate_current(long index) { return amounts[index]; }

static s_loaded_scenario scenario;
static s_structure_bsp_tag level;
static s_level_cluster places[PLACES];
static s_fog_entry fogs[FOGS];
static s_fog_entry_ramp_link links[LINKS];
static s_fog_cluster_distance near_places[PLACES];
static s_fog_entry *changed;

/* Returns the number of places that get a blended fog. The places share one fog with link_count links.
   The game writes the blends to changed and records each blend's index in near_places. */
static long changes(long place_count, long link_count)
{
	fogs[0].ramp_link_count = link_count;
	for (long i = 0; i < PLACES; i++)
	{
		near_places[i].cluster_index = i;
		near_places[i].ramped_entry_index = NONE;
	}
	return fog_clusters_apply_ramps(place_count, near_places, changed);
}

static void port_test(void)
{
	/* Two half-strength links leave a quarter of the original fog. The rest is the average of fogs 1 and 2. */
	real const two_link_start = 0.75f * (LAYER_SPACING + 2 * LAYER_SPACING) / 2.0f;

	for (long i = 0; i < FOGS; i++)
		fogs[i].first_layer_start = (real)(LAYER_SPACING * i);
	for (long i = 0; i < LINKS; i++)
	{
		links[i].fog_entry_index = (short)(1 + i % (FOGS - 1));
		links[i].interpolator_index = (short)i;
		amounts[i] = 0.5f;
	}
	fogs[0].ramp_links = links;
	scenario.fog_entry_count = FOGS;
	scenario.fog_entries = fogs;
	scenario.interpolator_count = LINKS;
	g_scenario = &scenario;
	level.clusters = places;
	g_loaded_level_section = &level;
	changed = (s_fog_entry *)memory_before_a_wall(ROOM * sizeof(s_fog_entry));

	limit_check(changes(1, 1) == 1 && changed[0].first_layer_start == LAYER_SPACING / 2.0f,
		"a fog half turned into one other lies between them");
	limit_check(changes(1, 2) == 1 && changed[0].first_layer_start == two_link_start,
		"with two others it lies between all three");
	limit_check(changes(ROOM, 2) == ROOM && near_places[ROOM - 1].ramped_entry_index == ROOM - 1,
		"24 places have such a fog");
	limit_check(told == 0, "nothing is said");
	limit_check(changes(1, 3) == 1 && changed[0].first_layer_start == two_link_start, "a third other is left out");
	limit_check(told == 1, "that limit is told");
	limit_check(changes(1, LINKS) == 1 && changed[0].first_layer_start == two_link_start, "so are many more");
	told = 0;
	limit_check(changes(ROOM + 1, 2) == ROOM && near_places[ROOM].ramped_entry_index == NONE,
		"a 25th place keeps its fog");
	limit_check(told == 1, "that limit is told too");
	/* Of 40 places in all, check the last one as well as the number of blends. */
	limit_check(changes(PLACES, 2) == ROOM && near_places[PLACES - 1].ramped_entry_index == NONE,
		"so do 40 places after the 24th");
}

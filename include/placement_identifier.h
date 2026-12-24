/* The identifier that ties an object to its placement in the scenario. The placement and the object (at
   +0xa4) each hold it, and it is compared to find the placement (scenario_find_placed_object) or the object
   (object_find_by_identifier). */

#ifndef PLACEMENT_IDENTIFIER_H
#define PLACEMENT_IDENTIFIER_H

struct s_scenario_identifier_ab
{
	long unique_id;
	short origin_bsp;
	char type;
	char source;
};
typedef char assert_scenario_identifier_ab_size[(sizeof(s_scenario_identifier_ab) == 8) ? 1 : -1];

/* True when the unique id, type and source agree. The origin bsp counts only for source 0. */
static inline bool placement_identifier_equal(s_scenario_identifier_ab const *identifier, s_scenario_identifier_ab const *other)
{
	bool match = true;
	match &= identifier->unique_id == other->unique_id;
	match &= identifier->type == other->type;
	match &= identifier->source == other->source;
	if (match && identifier->source == 0)
		match &= identifier->origin_bsp == other->origin_bsp;
	return match;
}

#endif

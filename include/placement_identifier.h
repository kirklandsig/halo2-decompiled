/* The identifier shared by a scenario placement and its live object. The game can use either
   one to look up the other. */

#ifndef PLACEMENT_IDENTIFIER_H
#define PLACEMENT_IDENTIFIER_H

#include "layout_checks.h"

/* Scenario sources 0 and 1 name placements. Objects created during play get source 2 and
   a new unique ID. Clearing an identifier sets its source, origin BSP and unique ID to NONE. */
struct s_placement_identifier
{
	long unique_id;
	short origin_bsp; /* NONE for objects created during play. */
	char type; /* Selects the scenario block for this object type. */
	char source;
};
CHECK_SIZE(s_placement_identifier, 8);

/* Compares the unique ID, type and source. Only source 0 also requires the same origin BSP. */
static inline bool placement_identifier_equal(
	s_placement_identifier const *identifier, s_placement_identifier const *other)
{
	enum { _placement_source_with_origin_bsp = 0 };
	bool match = true;
	match &= identifier->unique_id == other->unique_id;
	match &= identifier->type == other->type;
	match &= identifier->source == other->source;
	if (match && identifier->source == _placement_source_with_origin_bsp)
		match &= identifier->origin_bsp == other->origin_bsp;
	return match;
}

#endif

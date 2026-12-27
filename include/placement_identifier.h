/* The identifier shared by a scenario placement and its live object. The game can use either
   one to look up the other. */

#ifndef PLACEMENT_IDENTIFIER_H
#define PLACEMENT_IDENTIFIER_H

#include "layout_checks.h"

enum
{
	_placement_source_with_origin_bsp = 0,
	_placement_source_without_bsp_in_key = 1
};

/* Sources 0 and 1 identify scenario placements. Creating an object with source NONE assigns
   source 2 and a new unique ID. Otherwise the object keeps the supplied identifier.
   Deletion clears the source, origin BSP and unique ID to NONE and leaves the type alone. */
struct s_placement_identifier
{
	long unique_id;
	short origin_bsp; /* NONE for a newly assigned in-game ID and for some source 1 placements. */
	char type; /* Selects the scenario block for this object type. */
	char source;
};
CHECK_SIZE(s_placement_identifier, 8);

/* Returns true if the unique ID, type and source match and, for source 0, the origin BSP
   also matches. The origin BSP identifies the level section the object comes from. */
static inline bool placement_identifier_equal(
	s_placement_identifier const *identifier, s_placement_identifier const *other)
{
	bool match = true;
	match &= identifier->unique_id == other->unique_id;
	match &= identifier->type == other->type;
	match &= identifier->source == other->source;
	if (match && identifier->source == _placement_source_with_origin_bsp)
		match &= identifier->origin_bsp == other->origin_bsp;
	return match;
}

#endif

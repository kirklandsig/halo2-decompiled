/* The identifier shared by a scenario placement and its live object. The game can use either
   one to look up the other. */

#ifndef PLACEMENT_IDENTIFIER_H
#define PLACEMENT_IDENTIFIER_H

#include "layout_checks.h"

/* Where an identifier comes from. These two belong to objects that the scenario places. They differ in whether
   placement_identifier_equal compares the origin BSP. An identifier assigned by the game has source
   _placement_source_created_in_game (2, in object_base_type.h). */
enum
{
	_placement_source_with_origin_bsp = 0,
	_placement_source_ignoring_origin_bsp = 1
};

/* What identifies one object. A new object keeps the identifier it is given. If the given source is NONE, it gets
   _placement_source_created_in_game and a new unique ID instead.
   Deletion clears the source, origin BSP and unique ID to NONE and leaves the type alone. */
struct s_placement_identifier
{
	long unique_id;
	short origin_bsp; /* NONE for a newly assigned ID. Can be NONE with _placement_source_ignoring_origin_bsp. */
	char type; /* e_object_kind. It selects the scenario block that lists such objects. */
	char source; /* one of the sources above, or NONE */
};
CHECK_SIZE(s_placement_identifier, 8);

/* Returns true if the unique ID, type and source match and, with _placement_source_with_origin_bsp, the origin
   BSP also matches. The origin BSP identifies the level section the object comes from. */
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

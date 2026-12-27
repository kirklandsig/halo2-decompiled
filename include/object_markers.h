/* A model marker gives a named position and orientation on one of an object's nodes. */

#ifndef OBJECT_MARKERS_H
#define OBJECT_MARKERS_H

#include "base_definitions.h"
#include "real_math_types.h"

/* One result in the caller's marker array. */
struct s_object_marker
{
	short node_index;
	short unknown02;
	transform4x3f node_matrix;  /* marker relative to its node */
	transform4x3f matrix;  /* marker in the space of the node matrices, world space for object_find_markers */
	real scale;  /* copied from the model marker, zero for a fallback */
};

/* Writes up to count markers visible in the current region permutations (the active look of each model part)
   and returns how many it finds. Unless own_markers_only is set, the definition can direct the search to a
   parent and a hidden item in hand can use its holder. Provide at least one slot. With no match the first
   slot gets the requested object's first node. That fallback counts as one match for a zero name and none for
   any other name, including NONE. */
short object_find_markers(
	long object_index, long marker_name, s_object_marker *markers, short count, bool own_markers_only);

/* Writes the first matching marker and returns true. With no match it writes the first node's transform
   and returns true only for an empty (zero) name. */
static inline bool object_marker_get(long object_index, long marker_name, s_object_marker *marker)
{
	bool found;

	if (object_find_markers(object_index, marker_name, marker, 1, false))
		found = true;
	else
		found = false;
	return found;
}

#endif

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
	transform4x3f matrix;  /* marker in world space */
	real scale;  /* copied from the model marker, zero for a fallback */
};

/* Returns up to count matches. Unless own_markers_only is set, a parent or holder can supply markers.
   Provide at least one slot. Even with no match the first slot gets the requested object's first node.
   That fallback counts as one match only for a zero name. */
short object_find_markers(
	long object_index, long marker_name, s_object_marker *markers, short count, bool own_markers_only);

/* If no marker matches, the first node supplies the transform. Only an empty name accepts this fallback. */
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

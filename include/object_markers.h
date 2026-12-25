/* Markers: named points on an object's model, with the node they belong to and their place in the world. */

#ifndef OBJECT_MARKERS_H
#define OBJECT_MARKERS_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_object_marker
{
	short node_index;
	short unknown02;
	transform4x3f node_matrix;
	transform4x3f matrix;
	real scale;
};

/* Finds up to count markers of a name on an object and returns how many. When there is none, the first
   element gets the place of the object's first node; that counts as found only for the empty name. Unless
   own_markers_only is set, the markers are taken from the object that object_get_marker_source gives. */
short object_find_markers(long object_index, long marker_name, s_object_marker *markers, short count, bool own_markers_only);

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

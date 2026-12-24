/* OBJECT_MARKERS.H: the 0x70 byte object marker that object_find_markers fills
   (offsets checked against retail item_get_carried_position, 0x10ae60) */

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

/* the flag comes last: retail loads cl after ebx (the markers) at every call */
short object_find_markers(long object_index, long marker_name, s_object_marker *markers, short count, bool flag);

/* the first marker of that name on the object; false when it has none */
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

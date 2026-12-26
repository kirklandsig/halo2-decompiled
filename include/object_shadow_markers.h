/* During a cutscene, a visible, lit object can get a finer shadow around a named marker. */

#ifndef OBJECT_SHADOW_MARKERS_H
#define OBJECT_SHADOW_MARKERS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

enum { k_object_shadow_marker_limit = 16 };

/* One marker per object. Setting another marker on the same object replaces this one. */
struct s_object_shadow_marker
{
	long object_index;
	long marker_name; /* Zero accepts the first node. A missing named marker skips the shadow. */
	real radius; /* World radius of the sphere projected around the marker. */
};

/* The renderer visits the first g_object_shadow_marker_count entries. */
struct s_object_shadow_marker_storage
{
	s_object_shadow_marker entries[k_object_shadow_marker_limit];
};
CHECK_OFFSET(s_object_shadow_marker_storage, entries, 0x0);
CHECK_SIZE(s_object_shadow_marker_storage, 0xc0);

extern s_object_shadow_marker_storage g_object_shadow_markers;

#endif

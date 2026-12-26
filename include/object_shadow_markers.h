/* The objects around which a finer shadow is drawn, up to 16. object_shadow_marker_set changes the list,
   g_object_shadow_marker_count is its length, and light_render_marked_object_shadows draws the shadows. */

#ifndef OBJECT_SHADOW_MARKERS_H
#define OBJECT_SHADOW_MARKERS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

enum { k_object_shadow_marker_limit = 16 };

struct s_object_shadow_marker
{
	long object_index;
	long marker_name;
	real radius;
};

struct s_object_shadow_marker_storage
{
    s_object_shadow_marker entries[k_object_shadow_marker_limit];
};

extern s_object_shadow_marker_storage g_object_shadow_markers;
CHECK_OFFSET(s_object_shadow_marker_storage, entries, 0x0);

CHECK_SIZE(s_object_shadow_marker_storage, 0xc0);

#endif

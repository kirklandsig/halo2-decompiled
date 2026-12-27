/* The renderer groups visible geometry by pass and keeps the material and weight of each entry
   alongside the depth groups for transparent surfaces. A depth group lets the renderer sort an
   object and its attachments together when it draws camouflage or an overlay. */

#ifndef VISIBLE_GEOMETRY_LIST_H
#define VISIBLE_GEOMETRY_LIST_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "visible_geometry_entries.h"
#include "real_math_types.h"

enum
{
	k_visible_entry_limit = 850,
	k_replacement_material_limit = 192,
	/* An entry with this index keeps its own materials. */
	k_no_replacement_material = 0xff,
};

struct s_visibility_query;

/* The last index is k_no_depth_group, so only the preceding slots can hold groups. */
enum { k_depth_group_limit = 1 << k_visible_entry_depth_group_bits };

/* Submitting an object and its children can start a camouflage or overlay group. */
enum e_depth_group_type
{
	_depth_group_camouflage = 1,  /* drawn over a copy of the screen, several groups at once */
	_depth_group_overlay = 3,  /* with an overlay from a function of the object, one by one */
};

/* The material override supplies the depth, world position and screen rectangle.
   A camouflage draw can take unused groups of any type whose rectangles miss all those already chosen.
   The renderer sorts them together using their minimum depth and the center of their combined world bounds. */
struct s_transparent_depth_group
{
	real depth;
	point3f position;
	box2f screen_bounds;
	long type;  /* e_depth_group_type */
};

/* The first pass ends at previous. Later passes append entries from there up to current. */
struct s_visible_geometry_list
{
	long current;  /* Next free visible entry. */
	long previous;  /* Number retained from the camera pass. */
	s_visibility_query *query;  /* the query (visibility_query_record.h) whose finds are listed */
	union
	{
		byte weights_and_materials[2 * k_visible_entry_limit + sizeof(long) * k_replacement_material_limit];
		struct
		{
			/* A weight is one quarter of the projected diameter in pixels, rounded down.
			   The renderer limits it to the range 0 through 255. */
			byte weights[k_visible_entry_limit];
			byte material_indices[k_visible_entry_limit];  /* Slot in materials, or k_no_replacement_material. */
			long materials[k_replacement_material_limit];  /* Replacement material indices in order of submission. */
		};
	};
	long replacement_material_count;  /* Replacement materials in use. */
	s_transparent_depth_group depth_groups[k_depth_group_limit];
	long depth_group_count;  /* Highest depth group index in use plus one, or zero. */
};

CHECK_SIZE(s_transparent_depth_group, 0x24);
CHECK_OFFSET(s_transparent_depth_group, screen_bounds, 0x10);
CHECK_SIZE(s_visible_geometry_list, 0xe38);

/* The first-person renderer copies cached entries starting at previous. A copy past the
   last entry would overwrite the list state that follows the array. */
struct s_visible_geometry
{
	s_visible_geometry_entry visible_geometry_entries[k_visible_entry_limit];
	s_visible_geometry_list list;
};

CHECK_OFFSET(s_visible_geometry, visible_geometry_entries, 0x0);
CHECK_OFFSET(s_visible_geometry, list, 0x6a40);
CHECK_SIZE(s_visible_geometry, 0x6a40 + 0xe38);

extern s_visible_geometry g_visible_geometry;

#endif

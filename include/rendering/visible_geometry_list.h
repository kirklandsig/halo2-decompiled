/* The list of the geometry to draw, g_visible_geometry. visible_geometry_add fills it. The entries of the camera
   come first, then those of the light or shadow being drawn. The list also keeps the replacement material of each
   entry, its size on the screen and the depth groups for transparent surfaces.
   A depth group lets the renderer sort an object and its attachments together when it draws camouflage or an
   overlay. */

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

/* What a depth group is drawn for. Submitting an object and its children can start either kind. */
enum e_depth_group_type
{
	_depth_group_camouflage = 1,  /* drawn over a copy of the screen, several groups at once */
	_depth_group_overlay = 3,  /* with an overlay from a function of the object, one by one */
};

/* Entries that the renderer sorts and draws together, such as an object and its attachments.
   An entry with a replacement material supplies the depth, world position and screen rectangle.
   A camouflage draw can take unused groups of any type whose rectangles miss all those already chosen.
   The renderer sorts them together using their minimum depth and the center of their combined world bounds. */
struct s_transparent_depth_group
{
	real depth;
	point3f position;
	box2f screen_bounds;
	long type;  /* e_depth_group_type */
};

/* The state of the list of visible geometry. The entries of the camera are the first camera_entry_count. Each light
   or shadow starts again behind them, so its entries replace those of the one before it. */
struct s_visible_geometry_list
{
	long entry_count;  /* all entries, those of the camera and of the current light or shadow */
	long camera_entry_count;  /* the entries of the camera, which come first */
	s_visibility_query *query;  /* the query (visibility_query_record.h) whose finds are listed */
	union
	{
		/* the three arrays below as one block of bytes, which nothing reads */
		byte weights_and_materials[2 * k_visible_entry_limit + sizeof(long) * k_replacement_material_limit];
		struct
		{
			/* visible_geometry_add stores a quarter of the diameter in pixels, rounded down and clamped to a byte.
			   The first-person light pass reuses the weights in the slots where it copies entries.
			   render_queue_add_visible_part chooses by the weight how much detail the materials get. */
			byte screen_size_weights[k_visible_entry_limit];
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

/* The entries of the visible geometry, then the state of their list.
   The first-person renderer copies the entries that it kept for a light behind those of the camera. A copy past the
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

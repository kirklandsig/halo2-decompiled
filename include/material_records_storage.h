/* The renderer groups visible geometry by pass and keeps the material and weight of each entry
   alongside the depth groups for transparent surfaces. */

#ifndef MATERIAL_RECORDS_STORAGE_H
#define MATERIAL_RECORDS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "index_cache_storage.h"

enum
{
	k_visible_entry_limit = 850,
	k_visible_depth_group_words = 9,
	k_replacement_material_limit = 192,
	/* An entry with this index keeps its own materials. */
	k_no_replacement_material = 0xff,
};

struct s_bit_vector_pool;

/* One transparent group in the render queue. s_transparent_depth_group in depth_groups_storage.h
   reads these words as depth, position, projected rectangle and type. */
struct s_visible_geometry_depth_group
{
	dword values[k_visible_depth_group_words];
};

/* The first pass ends at previous. Later passes append entries from there up to current. */
struct s_visible_geometry_globals
{
	long current;  /* Next free visible entry. */
	long previous;  /* Number retained from the camera pass. */
	s_bit_vector_pool *state;  /* the query (visibility_storage.h) whose finds are listed */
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
	long count;  /* Replacement materials in use. */
	s_visible_geometry_depth_group entries[1 << k_visible_entry_depth_group_bits];
	long entry_count;  /* Highest depth group index in use plus one, or zero. */
};

CHECK_SIZE(s_visible_geometry_depth_group, 0x24);
CHECK_SIZE(s_visible_geometry_globals, 0xe38);

/* The first-person renderer copies cached entries starting at previous. A copy past the
   last entry would overwrite the list state that follows the array. */
struct s_material_records_storage
{
	s_visible_geometry_entry visible_geometry_entries[k_visible_entry_limit];
	s_visible_geometry_globals positions;
};

CHECK_OFFSET(s_material_records_storage, visible_geometry_entries, 0x0);
CHECK_OFFSET(s_material_records_storage, positions, 0x6a40);
CHECK_SIZE(s_material_records_storage, 0x6a40 + 0xe38);

extern s_material_records_storage g_material_records_storage;

#endif

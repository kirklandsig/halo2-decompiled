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
	k_replacement_material_limit = 192,
	/* In material_indices: the entry is drawn with its own materials */
	k_no_replacement_material = 0xff,
};

struct s_bit_vector_pool;

struct s_visible_geometry_depth_group
{
	dword values[9];
};

/* The first pass ends at previous. Later passes append entries from there up to current. */
struct s_visible_geometry_globals
{
	long current;
	long previous;
	s_bit_vector_pool *state;  /* the query (visibility_storage.h) whose finds are listed */
	union
	{
		byte weights_and_materials[0x9b0 - 0xc];
		struct
		{
			/* A weight is one quarter of the projected diameter in pixels, rounded down.
			   The renderer limits it to the range 0 through 255. */
			byte weights[k_visible_entry_limit];
			byte material_indices[k_visible_entry_limit];
			long materials[k_replacement_material_limit];
		};
	};
	long count;
	s_visible_geometry_depth_group entries[32];
	long entry_count;
};

/* The first-person renderer copies cached entries starting at previous. A copy past the
   last entry would overwrite the list state that follows the array. */
struct s_material_records_storage
{
	s_visible_geometry_entry visible_geometry_entries[k_visible_entry_limit];
	s_visible_geometry_globals positions;
};

extern s_material_records_storage g_material_records_storage;
CHECK_OFFSET(s_material_records_storage, visible_geometry_entries, 0x0);
CHECK_OFFSET(s_material_records_storage, positions, 0x6a40);

CHECK_SIZE(s_material_records_storage, 0x6a40 + 0xe38);

#endif

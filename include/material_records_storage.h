/* The renderer groups visible geometry by pass and keeps the material and weight of each entry
   alongside the depth groups for transparent surfaces. */

#ifndef MATERIAL_RECORDS_STORAGE_H
#define MATERIAL_RECORDS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "index_cache_storage.h"

struct s_visible_geometry_pass
{
	byte visibility_query_state[0x2a78];
	long active;
};

struct s_visible_geometry_depth_group
{
	dword values[9];
};

/* The first pass ends at previous. Later passes append entries from there up to current. */
struct s_visible_geometry_globals
{
	long current;
	long previous;
	s_visible_geometry_pass *state;
	union
	{
		byte weights_and_materials[0x9b0 - 0xc];
		struct
		{
			/* A weight is one quarter of the intensity, rounded down.
			   The renderer limits it to the range 0 through 255. */
			byte weights[850];
			/* An index of 0xff means the entry has no slot in the materials table. */
			byte material_indices[850];
			long materials[192];
		};
	};
	long count;
	s_visible_geometry_depth_group entries[32];
	long entry_count;
};

/* The positions follow all 850 entries in the same block. A copy into the entries can overwrite
   the positions, so the renderer stores them before the copy and reads them back afterward. */
struct s_material_records_storage
{
    s_visible_geometry_entry visible_geometry_entries[850];
    /* Holds the ends of the visible geometry list, its pass, and the weight and material of each entry */
    s_visible_geometry_globals positions;
};

extern s_material_records_storage g_material_records_storage;
typedef char assert_material_records_offset_0[(offsetof(s_material_records_storage, visible_geometry_entries) == 0x0) ? 1 : -1];
typedef char assert_material_records_offset_6a40[(offsetof(s_material_records_storage, positions) == 0x6a40) ? 1 : -1];

typedef char assert_material_records_size[(sizeof(s_material_records_storage) == 0x6a40 + 0xe38) ? 1 : -1];

#endif

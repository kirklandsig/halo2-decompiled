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

/* the record positions follow the 850 records in one object: a copy into
   the records may write them, so they are stored before and reloaded after */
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
			byte weights[850];
			byte material_indices[850];
			long materials[192];
		};
	};
	long count;
	s_visible_geometry_depth_group entries[32];
	long entry_count;
};

struct s_material_records_storage
{
    s_visible_geometry_entry visible_geometry_entries[850];
    s_visible_geometry_globals positions;
};

extern s_material_records_storage g_material_records_storage;
#define g_visible_geometry_entries (g_material_records_storage.visible_geometry_entries)
#define g_visible_geometry_globals (g_material_records_storage.positions)
typedef char assert_material_records_offset_0[(offsetof(s_material_records_storage, visible_geometry_entries) == 0x0) ? 1 : -1];
typedef char assert_material_records_offset_6a40[(offsetof(s_material_records_storage, positions) == 0x6a40) ? 1 : -1];

typedef char assert_material_records_size[(sizeof(s_material_records_storage) == 0x6a40 + 0xe38) ? 1 : -1];

#endif

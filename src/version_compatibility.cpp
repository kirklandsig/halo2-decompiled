// @flags /O2 /Gr
/* The versions of the game whose map files and saved game states this one can load: only its own. */

#include "base_definitions.h"
#include <string.h>

/* the version of this build, which is also written into the header of a saved game state */
extern char const g_game_state_build_version[] = "02.09.27.09809";

struct s_compatible_version
{
	char const *version;
	long unknown04;
};

extern s_compatible_version const g_version_compatibility_table[1] =
{
	{ g_game_state_build_version, 0x34000000 },
};

// Tells whether a map file or a saved game state of the given version can be loaded.
// @retail 0x12130
bool __stdcall version_is_compatible(char const *version)
{
	bool result = false;

	for (dword i = 0; i < sizeof(g_version_compatibility_table) / sizeof(g_version_compatibility_table[0]); i++)
	{
		if (!strcmp(version, g_version_compatibility_table[i].version))
		{
			result = true;
			break;
		}
	}
	return result;
}

/* the strings behind g_game_state_cache_path_format, g_saved_game_name_separator and
   g_saved_game_hdmu_map_path */
extern char const g_game_state_cache_path_template[] = "n:\\savegame%d.bin";
extern wchar_t const g_saved_game_type_separator_literal[] = L": ";
extern char const g_saved_game_hdmu_path_literal[] = "n:\\sgf\\hdmu.map";

// @flags /O2 /Gr
/* VERSION_COMPATIBILITY.CPP: the builds whose game states this one can load */

#include "base_definitions.h"
#include <string.h>

/* The game-state header also stores this version. */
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

/* Strings used by the saved-game cache and file entries at 0x470050 to 0x470058. */
extern char const g_game_state_cache_path_template[] = "n:\\savegame%d.bin";
extern wchar_t const g_saved_game_type_separator_literal[] = L": ";
extern char const g_saved_game_hdmu_path_literal[] = "n:\\sgf\\hdmu.map";

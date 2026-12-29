// @flags /O2 /Gr
/* Checks that map files and saved game states match this build. Also holds the paths and the name separator that
   saved games use. */

#include "base_definitions.h"
#include <string.h>
#include "version_compatibility.h"

/* The saved game state header also stores this version. */
extern char const g_game_state_build_version[] = "02.09.27.09809";

/* A build whose files this build accepts. */
struct s_compatible_version
{
	char const *version;
	long unknown04;  /* The check compares only the version. Nothing reads this value. */
};

extern s_compatible_version const g_version_compatibility_table[1] =
{
	{ g_game_state_build_version, 0x34000000 },
};

// Returns whether a file's version string is exactly that of this build.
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

/* Three strings for saved games: the path of a saved game state by slot number, the text between the type and the
   name in a save's full name, and a path that nothing reads. g_game_state_cache_path_format,
   g_saved_game_name_separator and g_saved_game_hdmu_map_path point to them. */
extern char const g_game_state_cache_path_template[] = "n:\\savegame%d.bin";
extern wchar_t const g_saved_game_type_separator_literal[] = L": ";
extern char const g_saved_game_hdmu_path_literal[] = "n:\\sgf\\hdmu.map";

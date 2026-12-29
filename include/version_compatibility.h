/* Checks that a map or a saved game comes from this build.
   The saved state path takes the slot number at %d. The separator follows the localized type name in a save's
   full name. Startup tries to create the directory of hdmu.map, but nothing here opens the file. */

#ifndef VERSION_COMPATIBILITY_H
#define VERSION_COMPATIBILITY_H

#include <stddef.h>

extern char const g_game_state_cache_path_template[];
extern wchar_t const g_saved_game_type_separator_literal[];
extern char const g_saved_game_hdmu_path_literal[];

/* Returns true only if the version is an exact, case-sensitive match for this build. */
bool __stdcall version_is_compatible(char const *version);

#endif

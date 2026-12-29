/* Checks that a map or a saved game comes from this build. Also declares the paths and the name separator used for
   saves. */

#ifndef VERSION_COMPATIBILITY_H
#define VERSION_COMPATIBILITY_H

#include <stddef.h>

extern char const g_game_state_cache_path_template[];
extern wchar_t const g_saved_game_type_separator_literal[];
extern char const g_saved_game_hdmu_path_literal[];

/* Returns true only if the version is an exact, case-sensitive match for this build. */
bool __stdcall version_is_compatible(char const *version);

#endif

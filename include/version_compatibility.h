/* Map files and saved game states pass the version check only if they match this build. */

#ifndef VERSION_COMPATIBILITY_H
#define VERSION_COMPATIBILITY_H

#include <stddef.h>

bool __stdcall version_is_compatible(char const *version);

extern char const g_game_state_cache_path_template[];
extern wchar_t const g_saved_game_type_separator_literal[];
extern char const g_saved_game_hdmu_path_literal[];

#endif

/* A save write uses the existing directory unless a new display name requires a copy first. */

#ifndef SAVED_GAME_FILE_WRITES_H
#define SAVED_GAME_FILE_WRITES_H

#include "base_definitions.h"
#include <stddef.h>

struct s_saved_game_file_task;

/* A rename holds the file lock while the copy task uses the shared buffer in the save cache. */
bool __fastcall saved_game_file_write_async(
	long file_index, wchar_t const *new_name, void *buffer, dword size, s_saved_game_file_task *task);

#endif

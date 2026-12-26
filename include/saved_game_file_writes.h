/* A save write uses the existing directory unless a new display name requires a copy first. */

#ifndef SAVED_GAME_FILE_WRITES_H
#define SAVED_GAME_FILE_WRITES_H

#include "base_definitions.h"
#include <stddef.h>

struct s_saved_game_file_task;

/* Returns whether a write of size bytes was queued. Keep buffer and task alive until completion. A changed,
   nonempty name requires the cache and locks the file while the worker copies it. */
bool __fastcall saved_game_file_write_async(
	long file_index, wchar_t const *new_name, void *buffer, dword size, s_saved_game_file_task *task);

#endif

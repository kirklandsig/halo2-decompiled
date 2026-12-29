/* Queues a background save by file index. A change of display name creates a new directory.
   The worker copies the auxiliary file there if it opens, then writes the main save. */

#ifndef SAVED_GAME_FILE_WRITES_H
#define SAVED_GAME_FILE_WRITES_H

#include "base_definitions.h"
#include <stddef.h>

struct s_saved_game_file_task;

/* Returns whether a write of size bytes was queued. Requires a known location.
   The worker reads buffer and updates task, so both must remain valid until completion.
   A null or empty new_name keeps the old name. A change, even in case alone, requires
   the cache and waits for the rename lock. */
bool __fastcall saved_game_file_write_async(
	long file_index, wchar_t const *new_name, void *buffer, dword size, s_saved_game_file_task *task);

#endif

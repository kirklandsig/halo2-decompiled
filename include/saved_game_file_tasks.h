/* The caller and the job thread share this record to track a save operation.
   Only signed auxiliary reads check for cancellation. */

#ifndef SAVED_GAME_FILE_TASKS_H
#define SAVED_GAME_FILE_TASKS_H

#include "base_definitions.h"
#include <xtl.h>
#include "files.h"
#include "job_queue.h"

struct s_saved_game_file_task
{
	volatile bool done;
	volatile bool is_cancellation_requested;
	volatile bool succeeded;
	byte unknown3;
	long state;
	/* A copy task stores its file and transfer state here in place of the path. */
	char path[256];
	real progress;
};

struct s_saved_game_file;
struct s_saved_game_file_location;

bool __fastcall saved_game_file_read_begin(
	void *buffer, dword size, bool non_roamable, s_saved_game_file_task *task, const char *path);
bool __fastcall saved_game_file_copy_begin(
	void *buffer, dword size, bool non_roamable, s_saved_game_file_task *task);

/* An unchanged name lets the write task skip the copy and use the existing location. */
s_saved_game_file *__fastcall saved_game_file_new(
	s_saved_game_file *file, long file_index, const s_saved_game_file_location *location);

/* A rename keeps the old directory in the file ID while the location changes to the new directory. */
s_saved_game_file *__fastcall saved_game_file_new_from_id(
	s_saved_game_file *file, long file_index, const wchar_t *display_name,
	const s_saved_game_file_location *location, void *buffer, bool *lock_free);

/* Queues a signed read. A null body pointer lets the caller keep just the verified header. */
bool __fastcall signed_file_read_begin(
	const char *path, void *header, dword header_size, void *body, dword body_size, bool non_roamable,
	s_saved_game_file_task *task);

/* A null header requests space for the file. In that case the job ignores the supplied body. */
bool __fastcall signed_file_write_begin(
	const char *path, void *header, dword header_size, void *body, dword body_size, bool non_roamable,
	s_saved_game_file_task *task);

#endif

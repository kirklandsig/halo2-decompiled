/* The job thread reads and writes signed saves, files that end in a signature computed from their data.
   A profile's auxiliary file holds the campaign checkpoint. Only auxiliary reads check for cancellation.
   The non_roamable flag ties a signature to this console. */

#ifndef SAVED_GAME_FILE_TASKS_H
#define SAVED_GAME_FILE_TASKS_H

#include "base_definitions.h"
#include "saved_game_storage.h"

/* One read or write of a save, shared by the caller and the worker, the job thread that does it.
   The caller keeps the task and data buffers alive until done. A queued job can still fail.
   succeeded decides, not error: a failed copy can leave error at _saved_game_error_none, and a successful
   auxiliary read leaves it at _saved_game_error_failed.
   The worker watches for cancellation. The menu watches progress instead, through the volatile field in
   s_saved_game_file_task_view. A background save from the menu uses s_storage_request, which starts with the
   fields of a task. The request holds its own copy of a profile or variant. A background campaign save
   keeps its checkpoint in a separate buffer borrowed from the texture cache. */
struct s_saved_game_file_task
{
	volatile bool done;
	volatile bool is_cancellation_requested;
	volatile bool succeeded;
	byte unknown03;
	long error;  /* e_saved_game_error */
	/* A copy task stores its file and transfer state here in place of the path. */
	char path[k_saved_game_path_capacity];
	real progress;  /* fraction from 0 to 1, or -1 to hide progress */
};
CHECK_OFFSET(s_saved_game_file_task, path, 8);
CHECK_OFFSET(s_saved_game_file_task, progress, 0x108);
CHECK_SIZE(s_saved_game_file_task, 0x10c);

struct s_saved_game_file;

/* Returns true if it queues a read of size bytes and a check of the signature that follows. */
bool __fastcall saved_game_file_read_begin(
	void *buffer, dword size, bool non_roamable, s_saved_game_file_task *task, const char *path);

/* Initializes and returns file for a write at the existing location, skipping the copy. */
s_saved_game_file *__fastcall saved_game_file_new(
	s_saved_game_file *file, long file_index, const s_saved_game_file_location *location);

/* Initializes and returns file for a rename. The old directory serves as the file ID while the location
   changes to the new directory. Copies up to k_saved_game_name_length characters of display_name.
   Supply k_saved_game_copy_chunk_size bytes in buffer.
   The worker sets *lock_free when the copy finishes or fails. */
s_saved_game_file *__fastcall saved_game_file_new_from_id(
	s_saved_game_file *file, long file_index, const wchar_t *display_name,
	const s_saved_game_file_location *location, void *buffer, bool *lock_free);

/* Returns true if it queues a write of size bytes using the file in task->path.
   For a rename the worker first copies the auxiliary file if it opens. If any step of the rename
   fails, the worker tries to delete the save under the proposed name and stops. It does this even
   if it could not create the directory. Otherwise it tries to delete the old save and update the
   location. It ignores both results and writes the main file. */
bool __fastcall saved_game_file_copy_begin(
	void *buffer, dword size, bool non_roamable, s_saved_game_file_task *task);

/* Returns true if it queues a read of the header and body. Both sizes count bytes.
   With a null body the worker still verifies both parts and keeps only the header. */
bool __fastcall signed_file_read_begin(
	const char *path, void *header, dword header_size, void *body, dword body_size, bool non_roamable,
	s_saved_game_file_task *task);

/* Returns true if it queues a write of the header, body and signature or a request to reserve space.
   Sizes count bytes. A null header requests space only. The worker then ignores the supplied body. */
bool __fastcall signed_file_write_begin(
	const char *path, void *header, dword header_size, void *body, dword body_size, bool non_roamable,
	s_saved_game_file_task *task);

#endif

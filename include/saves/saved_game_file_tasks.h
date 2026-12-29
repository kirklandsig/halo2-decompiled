/* Queues reads and writes of signed saves. A signature computed from the data follows it in the file.
   Reads ignore any bytes after the signature. The job thread does the work.
   One group of functions handles the main file of a save. Start at saved_game_file_read_begin for a
   read. For a write, build a file record with saved_game_file_new or saved_game_file_new_for_rename, then call
   saved_game_file_write_begin.
   The signed_file_ functions handle a profile's auxiliary file, which holds the campaign checkpoint as a
   header and a body. Only auxiliary reads check for cancellation.
   The non_roamable flag ties a signature to this console. */

#ifndef SAVED_GAME_FILE_TASKS_H
#define SAVED_GAME_FILE_TASKS_H

#include "base_definitions.h"
#include "saved_game_storage.h"

/* One read or write of a save, shared by the caller and the worker, the job thread that does it.
   The caller keeps the task and data buffers alive until done. A queued job can still fail.
   succeeded decides, not error: a failed copy can leave error at _saved_game_error_none, and a successful
   auxiliary read leaves it at _saved_game_error_failed.
   The worker checks is_cancellation_requested before each step of an auxiliary read, so it is volatile here.
   The menu watches progress instead, through s_saved_game_file_task_view (settings_and_options_screens.h),
   which makes that field volatile.
   A background save from the menu uses s_storage_request (saved_game_progress.h), which starts with the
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

/* Initializes and returns file for a rename to display_name, of which it copies up to k_saved_game_name_length
   characters. location is where the save lies now. The file remembers that directory, and its own location changes
   to the new directory once the worker creates it and reserves space for the main file.
   buffer holds k_saved_game_copy_chunk_size bytes for the copy of the auxiliary file.
   The worker sets *lock_free when the copy finishes or fails. */
s_saved_game_file *__fastcall saved_game_file_new_for_rename(
	s_saved_game_file *file, long file_index, const wchar_t *display_name,
	const s_saved_game_file_location *location, void *buffer, bool *lock_free);

/* Returns true if it queues a write of size bytes from buffer to the main file of a save, with or without a
   rename. The caller must first build the file record in task->path with saved_game_file_new or
   saved_game_file_new_for_rename.
   For a rename the worker first copies the auxiliary file if it opens. If any step of the rename
   fails, the worker tries to delete the save under the proposed name and stops. It does this even
   if it could not create the directory. Otherwise it tries to delete the old save and update the
   location. It ignores both results and writes the main file. */
bool __fastcall saved_game_file_write_begin(
	void *buffer, dword size, bool non_roamable, s_saved_game_file_task *task);

/* Returns true if it queues a read of the auxiliary file at path: its header, its body and a check of the
   signature that covers both. Both sizes count bytes.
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

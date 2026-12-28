/* Starts Xbox Live tasks to find games, list a host and update the available slots in a session.
   Also names the playlist files and provides two checks for the progress of online tasks. */

#ifndef ONLINE_MATCHMAKING_H
#define ONLINE_MATCHMAKING_H

#include "base_definitions.h"
#include <stddef.h>

struct s_online_match_session_info;
struct s_online_match_search_input;

/* The cached and downloaded playlist files share a name. Descriptions use a separate path. */
extern char const g_matchmaking_hopper_cache_filename[];
extern char const g_matchmaking_hopper_descriptions_path_literal[];
extern wchar_t const g_matchmaking_hopper_download_filename[];

/* Copies matching sessions into output and sets *capacity to the number copied, or zero on failure.
   Examines at most the first *capacity results and accepts only those with exactly seven readable properties.
   A rejected result can leave its key, ID, address and slot counts in the first unused slot. */
void __fastcall online_match_search_get_results(long task_index, s_online_match_session_info *output, word *capacity);

/* Starts a search for up to k_maximum_match_search_results games. Returns its task index or NONE.
   This call, online_match_session_create and online_match_session_update refuse to start while more than two
   tasks of their kind exist. That test never succeeds because online_task_exists returns at most one. */
long __fastcall online_match_search(const s_online_match_search_input *input);

/* Starts listing a session with the online service and returns the task, or NONE.
   online_match_session_get_info reads the key and id that the service gives it. */
long __fastcall online_match_session_create(const s_online_match_session_info *session);

/* Returns true when the caller can stop waiting for the session listing. Returns false while the task
   is unfinished. On success writes the session ID, key and local address. On failure clears info.
   A missing task returns true and leaves info unchanged. */
bool __fastcall online_match_session_get_info(long task_index, s_online_match_session_info *info);

/* Sends slot counts and properties to the service. Returns the task index or NONE on failure or a zero ID. */
long __fastcall online_match_session_update(const s_online_match_session_info *session);

/* Tells whether a task has ended, and in succeeded whether it did so without an error. A task that is
   gone, or a lost logon, counts as ended without success. */
bool __fastcall online_task_get_finished(long task_index, bool *succeeded);

/* Advances the task and returns true if it fails with any error except k_online_error_unknown_session.
   That error returns false because the session may already be gone. */
bool __fastcall online_task_continue_failed(long task_index);

#endif

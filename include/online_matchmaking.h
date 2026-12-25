/* The online tasks of matchmaking: searching for sessions (task type 6), listing a session of this machine
   with the online service (type 7), keeping its listing up to date (type 10), and reading their
   results. */

#ifndef ONLINE_MATCHMAKING_H
#define ONLINE_MATCHMAKING_H

#include "base_definitions.h"
#include <stddef.h>

struct s_online_match_session_info;
struct s_range_input;
struct s_online_match_session_info;
struct s_online_match_session_info;

/* Examines at most the first *capacity search results. */
void __fastcall online_match_search_get_results(long task_index, s_online_match_session_info *output, word *capacity);

/* Starts a search for up to 50 sessions and returns its task, or NONE. online_task_exists returns at most
   1, so the limit on tasks at the same time never applies, here and when a session is created or
   updated. */
long __fastcall online_match_search(const s_range_input *input);

/* Starts listing a session with the online service and returns the task, or NONE.
   online_match_session_get_info reads the key and id that the service gives it. */
long __fastcall online_match_session_create(const s_online_match_session_info *session);

/* Reads the key and id of a session once the task that lists it has ended, and adds this machine's
   address. */
bool __fastcall online_match_session_get_info(long task_index, s_online_match_session_info *info);

/* Starts sending the player counts and properties of a listed session to the online service. Returns the
   task, or NONE; a session without an id is not listed and gets none. */
long __fastcall online_match_session_update(const s_online_match_session_info *session);

/* Tells whether a task has ended, and in succeeded whether it did so without an error. A task that is
   gone, or a lost logon, counts as ended without success. */
bool __fastcall online_task_get_finished(long task_index, bool *succeeded);

bool __fastcall online_task_continue_failed(long task_index);

extern char const g_matchmaking_hopper_cache_filename[];
extern char const g_matchmaking_hopper_descriptions_path_literal[];
extern wchar_t const g_matchmaking_hopper_download_filename[];

#endif

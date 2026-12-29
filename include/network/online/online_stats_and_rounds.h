/* Checks a statistics write and distinguishes a temporary Xbox Live error when extending a round.
   A round is one match registered with the online service. An extension asks the service to keep
   the registration alive longer.
   These are two of the functions in online_stats_and_rounds.cpp. The others start the tasks and read statistics.
   The game calls them from online_session_and_ratings.cpp, which includes this header. */

#ifndef ONLINE_STATS_AND_ROUNDS_H
#define ONLINE_STATS_AND_ROUNDS_H

/* Returns true if the service supplies a successful statistics write result. Checks only while
   connected and after the task has results or finishes. */
bool __fastcall online_stats_write_succeeded(long task_index);

/* Advances the task and returns true only if the service says the round extension is unavailable.
   This error lets the round stay registered. */
bool __fastcall online_round_extension_unavailable(long task_index);

#endif

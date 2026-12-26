/* Checks a statistics write and distinguishes a temporary Xbox Live error when extending a round. */

#ifndef ONLINE_STATS_AND_ROUNDS_H
#define ONLINE_STATS_AND_ROUNDS_H

/* True only while connected, once a task with results or a finished task supplies a write result. */
bool __fastcall online_stats_write_succeeded(long task_index);

/* Advances the task. Returns true only for the extension error that lets the round stay registered. */
bool __fastcall online_task_service_unavailable(long task_index);

#endif

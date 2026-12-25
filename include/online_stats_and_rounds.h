/* The online tasks that read and write statistics, and those that register an online round, extend it and
   report its results. */

#ifndef ONLINE_STATS_AND_ROUNDS_H
#define ONLINE_STATS_AND_ROUNDS_H

/* Only a running or finished task can supply a write result while signed in. */
bool __fastcall online_stats_write_succeeded(long task_index);

bool __fastcall online_task_service_unavailable(long task_index);

#endif

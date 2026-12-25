/* What the interface shows of an online task: the progress of a transfer, and the error string for the
   result the task failed with. */

#ifndef ONLINE_TASK_RESULTS_H
#define ONLINE_TASK_RESULTS_H

#include "base_definitions.h"

/* Reports storage transfer progress from 0 to 1. If the task is gone or the progress cannot be read, it
   sets progress to zero and returns false. */
bool __fastcall online_task_transfer_get_fraction_done(long task_index, real *progress);

/* The error dialog uses string 0x6f for results missing from the table. */
dword __fastcall online_result_get_error_string(dword result);

#endif

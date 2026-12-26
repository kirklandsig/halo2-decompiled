/* The menus show the progress of Xbox Live file transfers and choose a dialog from a task's result. */

#ifndef ONLINE_TASK_RESULTS_H
#define ONLINE_TASK_RESULTS_H

#include "base_definitions.h"

/* Returns true if it reads the storage transfer progress and writes it as a fraction from 0 to 1.
   If the task is gone or the progress cannot be read, it sets progress to zero and returns false. */
bool __fastcall online_task_transfer_get_fraction_done(long task_index, real *progress);

/* Returns an e_dialog for a service result, including the notice of a waiting account message.
   Results missing from the table share one error dialog. */
dword __fastcall online_result_get_error_dialog(dword result);

#endif

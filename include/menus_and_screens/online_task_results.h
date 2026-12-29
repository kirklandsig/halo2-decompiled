/* Reads the progress of an Xbox Live file transfer and chooses the dialog for a service result.
   No menu shows the progress. The wait screen's callbacks use the dialogs to report failed tasks. */

#ifndef ONLINE_TASK_RESULTS_H
#define ONLINE_TASK_RESULTS_H

#include "base_definitions.h"

/* Returns true if it reads the storage transfer progress and writes it as a fraction from 0 to 1.
   If the task is gone or the progress cannot be read, it sets progress to zero and returns false. */
bool __fastcall online_task_transfer_get_fraction_done(long task_index, real *progress);

/* Returns the number of the dialog for a service result, including the notice of a waiting account message.
   e_dialog (dialog_screens.h) names only some of these numbers. Results missing from the table in
   online_task_results.cpp share one error dialog. */
dword __fastcall online_result_get_error_dialog(dword result);

#endif

/* The caller and the job thread share this record to track a save operation.
   Only signed auxiliary reads check for cancellation. */

#ifndef SAVED_GAME_FILE_TASKS_H
#define SAVED_GAME_FILE_TASKS_H

#include "base_definitions.h"
#include <xtl.h>
#include "files.h"
#include "job_queue.h"

struct s_saved_game_file_task
{
	volatile bool done;
	volatile bool is_cancellation_requested;
	volatile bool succeeded;
	byte unknown3;
	long state;
	/* A copy task stores its file and transfer state here in place of the path. */
	char path[256];
	real progress;
};

#endif

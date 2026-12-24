/* SAVED_GAME_FILE_TASKS.H: saved game files on the Xbox hard disk
   (src/saved_game_file_tasks.cpp); the file references they use are in files.h and
   the asynchronous tasks that run them in job_queue.h */

#ifndef SAVED_GAME_FILE_TASKS_H
#define SAVED_GAME_FILE_TASKS_H

#include "base_definitions.h"
#include <xtl.h>
#include "files.h"
#include "job_queue.h"

/* the state of a saved game file operation */
struct s_saved_game_file_task
{
	/* written by the job thread that runs the operation, while its caller waits */
	volatile bool done;
	volatile bool is_cancellation_requested;
	volatile bool succeeded;
	byte unknown3;
	long state;
	char path[256];
	real progress;
};

#endif

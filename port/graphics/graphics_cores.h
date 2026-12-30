/* Which cores finish pictures, and the optional restriction to fast cores.
   Call port_cores_game on the game thread before it can send a picture to the
   second drawing thread. Each thread counts its own pictures. Read both counts
   only after the queued swap has finished, while the game owns the device. */
#ifndef PORT_GRAPHICS_CORES_H
#define PORT_GRAPHICS_CORES_H

#include <stdint.h>

struct port_core_count
{
	uint64_t fast, total;
};

struct port_core_report
{
	char names[128]; /* CPU numbers, "all alike" or "pace unknown" */
	struct port_core_count game, second;
};

void port_cores_game(void);
void port_cores_second(void);
void port_cores_picture(int second);
extern struct port_core_report port_core_report;

/* Call port_cores_before_create before starting any thread, even before
   the graphics device exists. It temporarily removes the parent's fast
   core restriction because the child inherits the parent's allowed cores.
   It returns true if the restriction needs to be restored.
   Pass the result to port_cores_after_create even if the start fails. */
int port_cores_before_create(void);
void port_cores_after_create(int restore);

#ifdef __linux__
#include <sched.h>

void port_cores_resumed(void);

#ifdef CPU_SETSIZE
/* The original set of cores that new workers inherit while this thread
   is restricted. If NULL, use this thread's current set to count workers. */
extern __thread const cpu_set_t *port_worker_cores;

/* Put the allowed cores with at least half the highest reading in FAST
   and return their count. Return zero if no complete set of readings
   is available. Read CPU capacities from FOLDER.
   For the worker count, pass NULL for ALIKE to use capacity alone.
   For the report, pass a pointer to receive whether all readings are
   equal. If any capacity is missing, use maximum frequencies for all
   allowed cores instead. */
int port_fast_cores(const char *folder, const cpu_set_t *allowed, cpu_set_t *fast, int *alike);
#endif
#endif
#endif

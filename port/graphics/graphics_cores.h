/* Which cores finish pictures, and the optional restriction to fast cores.
   Call port_cores_game on the game thread before it can send a picture to the
   second drawing thread. When sampling, each thread counts its own pictures.
   Read both counts only after the queued swap has finished, while the game
   owns the device. */
#ifndef PORT_GRAPHICS_CORES_H
#define PORT_GRAPHICS_CORES_H

#include <stdint.h>

struct port_core_count
{
	uint64_t fast, total;
};

struct port_core_report
{
	char names[128]; /* empty, "pace unknown", or CPU list or "all alike" with method on next line */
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

/* Read one measure for every allowed CPU, indexed by CPU number.
   Return false if any reading is missing. Leave other slots at zero
   in the caller's zero-filled array. The cutoff is half the highest
   reading, rounded up. */
int port_read_paces(const char *folder, const cpu_set_t *allowed, const char *what, long *pace);
long port_fast_cutoff(long const *pace, long count);
#endif
#endif
#endif

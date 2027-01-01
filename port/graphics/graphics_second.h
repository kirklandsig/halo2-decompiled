/* port/graphics/graphics_second.h: the second thread, which runs the device's calls beside the game
   (HALO2_PORT_SECOND_THREAD, docs/device.md "A second thread for the drawing").

   graphics_second.c has the queue and its thread and knows nothing of the calls in it.
   graphics_calls.c puts calls in with all they need. graphics_calls_after.c has calls that wait for them.

   The device belongs to one thread at a time. A clear on the game's thread can open the queue.
   From the next queued call on the device is the second thread's. The game's thread queues its
   calls. It still manages the push buffer and can read some completed visibility tests.
   A queued swap closes the queue to new draws but leaves the device with the reader.
   The first call needing the device back waits for the swap too (port_calls_finish). */
#ifndef PORT_GRAPHICS_SECOND_H
#define PORT_GRAPHICS_SECOND_H

#include "graphics_core.h"

/* ---- the queue and its thread (graphics_second.c) ---- */

/* HALO2_PORT_SECOND_THREAD selects when the second thread runs queued calls.
   Unset or 0 turns it off. 1 turns it on. In late mode, a test, the game's
   thread releases calls only when it waits for room or for calls to finish.
   In check mode, graphics_calls_check.c takes a checksum of a recorded
   memory range when a queued draw first needs it and again when all calls finish.
   The table holds a limited number of ranges. Both times it skips ranges
   that overlap a recorded render target because the device can write there. */
enum port_second_mode
{
	PORT_SECOND_OFF,
	PORT_SECOND_ON,
	PORT_SECOND_LATE,
	PORT_SECOND_CHECK
};
int port_second_mode(void);
/* Starts the second thread if needed. Returns 1 when it runs. Returns 0 if the setting is
   off or a start failed for lack of a second processor or thread. A failure is final. */
int port_second_ready(void);
/* Reserves BYTES in the queue and returns a pointer to them. Returns NULL if the call
   is too large. Waits for room if the queue is full. The game's thread must fill
   the bytes before it requests another call, lets calls run or waits for them.
   The second thread passes the bytes to RUN when the call's turn comes. */
void *port_second_call(void (*run)(void const *call), size_t bytes);
/* Lets the second thread run the calls queued so far. Does nothing in late mode. */
void port_second_go(void);
/* Lets all calls queued so far run and waits for them to finish, even in late mode. */
void port_second_wait(void);
/* Waits until every queued call has run, then ends the second thread. Does nothing where the thread does
   not run or is itself the caller. */
void port_second_end(void);
/* whether the caller is the second thread */
int port_second_here(void);

/* The window belongs to the game's thread. The reader lends it the pixels
   or target until SHOW returns. The game answers during its pace or queue wait. */
void port_second_show_window(void (*show)(void *), void *picture);
int port_second_window_waiting(void);
void port_second_take_window(void);
void port_pace_wake(void);

/* The game paces a queued swap and finishes it when it takes the device back. */
void port_swap_pace(void);
void port_swap_finish(int queued);
void port_present_complete(void);

/* ---- the game's calls (graphics_calls.c) ---- */

/* A nonzero value means a clear on the game's thread opened this picture to queuing.
   Vulkan was on, push recording was off, no film was on screen
   and the second thread was ready. */
extern int port_calls_open;
/* graphics_test_calls.h declares two more, as the tests use them too. port_calls_away is nonzero while the
   device is the second thread's. port_calls_finish waits until every queued call has run and gives the
   device back to the game's thread. Only the thread that queues the calls can wait. */

/* port_calls_words queues count push words, the commands the game writes into the push buffer itself.
   If they are too many for the queue, it waits for the queued calls and runs the words at once.
   port_calls_vertex_anew queues a call that drops a partial inline vertex, so that the next word of an
   inline array begins a vertex. graphics_push.c calls both while port_calls_away is set.
   If the queue is closed, both wait for queued calls and run their work at once. */
void port_calls_words(DWORD const *words, DWORD count);
void port_calls_vertex_anew(void);
/* the game's own texture header where HEADER is the second thread's copy of one, else HEADER */
void const *port_calls_header_of(void const *header);

/* ---- the check (graphics_calls_check.c) ---- */

/* Checks the recorded memory ranges against their checksums from when the
   draws were queued. It skips checks for ranges that overlap a recorded
   render target and reports at most PORT_KEPT_LINES changes per run.
   Call it only after every queued call has run. */
void port_calls_check_done(void);

#endif

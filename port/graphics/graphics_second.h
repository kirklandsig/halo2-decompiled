/* port/graphics/graphics_second.h: the second thread, which runs the device's calls beside the game
   (HALO2_PORT_SECOND_THREAD, docs/device.md "A second thread for the drawing").

   graphics_second.c has the queue and its thread and knows nothing of the calls in it.
   graphics_calls.c puts calls in with all they need. graphics_calls_after.c has calls that wait for them.

   The device belongs to one thread at a time. It is the game's thread's, as without this setting, until
   the first clear of a picture is done. From the next queued call on it is the second thread's: the game's
   thread queues its calls and touches nothing of the device. A question that only the device can answer,
   and the picture's end, wait until every queued call has run; then the device is the game's thread's
   again (port_calls_finish). */
#ifndef PORT_GRAPHICS_SECOND_H
#define PORT_GRAPHICS_SECOND_H

#include "graphics_core.h"

/* ---- the queue and its thread (graphics_second.c) ---- */

/* the setting: unset or 0, off; 1, on; late (a test), on, and no call runs before the game's thread
   waits for room or for the calls to run. With check, each piece of the game's memory is summed up
   when first needed by a queued draw and once more when all have run (graphics_calls_check.c) */
enum port_second_mode
{
	PORT_SECOND_OFF,
	PORT_SECOND_ON,
	PORT_SECOND_LATE,
	PORT_SECOND_CHECK
};
int port_second_mode(void);
/* the thread, started if need be; 0 where the setting is off, the game has only one processor to run on,
   or the host gives no thread */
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
/* the thread ends, its queue empty */
void port_second_end(void);
/* whether the caller is the second thread */
int port_second_here(void);

/* ---- the game's calls (graphics_calls.c) ---- */

/* the calls of this picture may be queued: its first clear is done, and the card draws */
extern int port_calls_open;
/* (graphics_test_calls.h) port_calls_away: the device is the second thread's now; port_calls_finish:
   every queued call run, and the device the game's thread's again. Only that thread can wait */
/* the push words the game wrote itself, and that an inline vertex starts anew after them (graphics_push.c) */
void port_calls_words(DWORD const *words, DWORD count);
void port_calls_vertex_anew(void);
/* the game's own texture header where HEADER is the second thread's copy of one, else HEADER */
void const *port_calls_header_of(void const *header);

/* ---- the check (graphics_calls_check.c) ---- */

/* every queued call has run: what the draws among them referred to, compared with what it was */
void port_calls_check_done(void);

#endif

/* Antennas: flexible chains of nodes that hang from a marker of an object and swing as it moves. */

#ifndef FLEXIBLE_CHAIN_H
#define FLEXIBLE_CHAIN_H

#include "base_definitions.h"

void __stdcall antennas_pool_create();

/* Makes the antenna pool valid and empties it. */
void __stdcall antennas_activate();

void __stdcall antennas_deactivate();

/* Lets go of the antenna pool without freeing it. */
void __stdcall antennas_pool_forget();

/* Creates an antenna on an object, with its nodes in the rest shape of its definition. It starts at the
   origin of the world, and antenna_follow_marker takes it to its object. Returns NONE if the pool is
   full. */
long __stdcall antenna_chain_create(long tag_index, long object_index);

void __stdcall antenna_chain_release(long index);

/* Resets the idle counter of a swinging antenna. If more than five frame updates have passed since the last reset,
   the antenna first catches up with three steps of a twentieth of a second each. */
void __stdcall antenna_catch_up(long unused, long index);

/* Queues an antenna for sorted drawing at the place where it is attached, in render group 0 only. */
void __stdcall antenna_queue_draw(short mode, long index);

/* Advances a swinging antenna by at most a fifteenth of a second per frame update.
   The fifth update without antenna_catch_up skips the step. */
void __stdcall antennas_chains_advance_all(real dt);

#endif
